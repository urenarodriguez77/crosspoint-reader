#include "MossPlannerActivity.h"

#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "FreeInkUIIcon.h"
#include "MappedInputManager.h"
#include "MossDumpActivity.h"
#include "MossFocusActivity.h"
#include "MossFocusLog.h"
#include "MossIcons.h"
#include "MossInboxActivity.h"
#include "MossMoodActivity.h"
#include "MossOrientation.h"
#include "MossPopup.h"
#include "MossRoutines.h"
#include "MossRoutinesActivity.h"
#include "MossSyncActivity.h"
#include "MossWins.h"
#include "MossWinsActivity.h"
#include "MossWorldListActivity.h"
#include "MossWriterListActivity.h"
#include "activities/ActivityManager.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {
constexpr const char* ADD_LABEL = "+ Add task";
constexpr int PANEL_PERCENT = 32;
constexpr int PANEL_GAP = 16;
constexpr int PANEL_PAD = 10;
constexpr int GRID_COLUMNS = 4;
constexpr int GRID_ROWS = 2;  // eight icon buttons
constexpr int GRID_GAP = 8;
constexpr int STAT_ICON = 20;
constexpr uint8_t CTRL_MASK = 0x11;  // left or right Ctrl in HID modifier bits

constexpr int KEY_LABEL_H = 16;
}  // namespace

const MossPlannerActivity::PanelIcon MossPlannerActivity::PANEL_ICONS[PANEL_BUTTONS] = {
    {icon_moss_writing_32, PANEL_WRITING, "Tab"}, {icon_moss_dump_32, PANEL_DUMP, "D"},
    {icon_moss_focus_32, PANEL_FOCUS, "F"},       {icon_moss_routines_32, PANEL_ROUTINES, "R"},
    {icon_moss_mood_32, PANEL_MOOD, "E"},         {icon_moss_wins_32, PANEL_WINS, "W"},
    {icon_moss_sync_32, PANEL_SYNC, "S"},         {icon_moss_worlds_32, PANEL_WORLDS, "B"},
};

MossPlannerActivity::MossPlannerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("MossPlanner", renderer, mappedInput, /*wantsTouchLongPress=*/true) {}

void MossPlannerActivity::onEnter() {
  MossOrientation::enter(renderer);
  UiListActivity::onEnter();
  app.on(ACTION_PANEL, &MossPlannerActivity::panelTrampoline, this);
  MossTaskStore::load(tasks);
  focusStats = MossFocusLog::load();
  loadRoutineProgress();
  rebuildRows();
  // Start on the first open task (Top 3 first) so the next thing to do is selected.
  nav.selected = 0;
  for (size_t row = 0; row < rowTask.size(); ++row) {
    const int t = rowTask[row];
    if (t >= 0 && !tasks[t].done) {
      nav.selected = static_cast<int>(row);
      break;
    }
  }
}

void MossPlannerActivity::onExit() {
  taskMenu.dismiss();
  UiListActivity::onExit();
  MossOrientation::leave(renderer);
}

void MossPlannerActivity::reloadTasks() {
  focusStats = MossFocusLog::load();
  loadRoutineProgress();
  MossTaskStore::load(tasks);
  rebuildRows();
  requestUpdate();
}

void MossPlannerActivity::loadRoutineProgress() {
  std::vector<MossRoutine> routines;
  std::vector<std::string> checks;
  MossRoutines::load(routines);
  MossRoutines::loadChecks(MossRoutines::today(), checks);
  routineSteps = 0;
  routineDone = 0;
  for (const auto& r : routines) {
    for (const auto& step : r.steps) {
      ++routineSteps;
      if (std::find(checks.begin(), checks.end(), MossRoutines::key(r.name, step)) != checks.end()) ++routineDone;
    }
  }
}

void MossPlannerActivity::openWins() {
  auto wins = makeUniqueNoThrow<MossWinsActivity>(renderer, mappedInput);
  if (!wins) {
    LOG_ERR("MOSS", "OOM: wins");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(wins), [this](const ActivityResult&) { requestUpdate(); });
}

void MossPlannerActivity::openWorlds() {
  auto worlds = makeUniqueNoThrow<MossWorldListActivity>(renderer, mappedInput);
  if (!worlds) {
    LOG_ERR("MOSS", "OOM: worlds");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(worlds), [this](const ActivityResult&) { requestUpdate(); });
}

void MossPlannerActivity::openMood() {
  auto mood = makeUniqueNoThrow<MossMoodActivity>(renderer, mappedInput);
  if (!mood) {
    LOG_ERR("MOSS", "OOM: mood");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(mood), [this](const ActivityResult&) { requestUpdate(); });
}

void MossPlannerActivity::openRoutines() {
  auto routines = makeUniqueNoThrow<MossRoutinesActivity>(renderer, mappedInput);
  if (!routines) {
    LOG_ERR("MOSS", "OOM: routines");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(routines), [this](const ActivityResult&) { reloadTasks(); });
}

void MossPlannerActivity::openFocus() {
  const int t = taskAt(nav.selected);
  auto focus = makeUniqueNoThrow<MossFocusActivity>(renderer, mappedInput,
                                                    t >= 0 && !tasks[t].done ? tasks[t].text : std::string());
  if (!focus) {
    LOG_ERR("MOSS", "OOM: focus");
    return;
  }
  app.clearTapFlash();
  // Back from focus with new XP for the summary.
  startActivityForResult(std::move(focus), [this](const ActivityResult&) { reloadTasks(); });
}

void MossPlannerActivity::openDump(const bool quickCapture) {
  std::unique_ptr<Activity> next;
  if (quickCapture) {
    next = makeUniqueNoThrow<MossDumpActivity>(renderer, mappedInput);
  } else {
    next = makeUniqueNoThrow<MossInboxActivity>(renderer, mappedInput);
  }
  if (!next) {
    LOG_ERR("MOSS", "OOM: brain dump");
    return;
  }
  app.clearTapFlash();
  // Sorting thoughts can add tasks, so reload the list on return.
  startActivityForResult(std::move(next), [this](const ActivityResult&) { reloadTasks(); });
}

void MossPlannerActivity::panelTrampoline(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<MossPlannerActivity*>(user);
  switch (event.value) {
    case PANEL_WRITING:
      self->openWriting();
      break;
    case PANEL_DUMP:
      self->openDump(false);
      break;
    case PANEL_FOCUS:
      self->openFocus();
      break;
    case PANEL_ROUTINES:
      self->openRoutines();
      break;
    case PANEL_MOOD:
      self->openMood();
      break;
    case PANEL_SYNC:
      self->openBackup();
      break;
    case PANEL_WINS:
      self->openWins();
      break;
    case PANEL_WORLDS:
      self->openWorlds();
      break;
    default:
      break;
  }
}

void MossPlannerActivity::openBackup() {
  auto sync = makeUniqueNoThrow<MossSyncActivity>(renderer, mappedInput);
  if (!sync) {
    LOG_ERR("MOSS", "OOM: backup");
    return;
  }
  app.clearTapFlash();
  // A sync can bring new tasks from Drive.
  startActivityForResult(std::move(sync), [this](const ActivityResult&) { reloadTasks(); });
}

void MossPlannerActivity::rebuildRows() {
  rowTask.clear();
  // Top 3 in slot order, then everything else in file order.
  for (uint8_t slot = 1; slot <= MossTaskStore::TOP_SLOTS; ++slot) {
    for (size_t i = 0; i < tasks.size(); ++i) {
      if (tasks[i].top == slot) rowTask.push_back(static_cast<int>(i));
    }
  }
  topCount = static_cast<int>(rowTask.size());
  for (size_t i = 0; i < tasks.size(); ++i) {
    if (tasks[i].top == 0) rowTask.push_back(static_cast<int>(i));
  }
  if (tasks.size() < MossTaskStore::MAX_TASKS) rowTask.push_back(-1);

  // Labels first: rowItems keep pointers into rowLabels.
  rowLabels.assign(rowTask.size(), {});
  topDone = laterOpen = 0;
  int doneCount = 0;
  for (size_t row = 0; row < rowTask.size(); ++row) {
    const int t = rowTask[row];
    if (t < 0) continue;
    const auto& task = tasks[t];
    if (task.top > 0) {
      rowLabels[row] = std::to_string(task.top) + "   " + task.text;
      if (task.done) ++topDone;
    } else if (!task.done) {
      ++laterOpen;
    }
    if (task.done) ++doneCount;
  }

  rowItems.clear();
  rowItems.reserve(rowTask.size());
  for (size_t row = 0; row < rowTask.size(); ++row) {
    const int t = rowTask[row];
    fui::ListItem item;
    item.actionValue = static_cast<int16_t>(row);
    if (t < 0) {
      item.label = ADD_LABEL;
      item.bold = true;
    } else {
      item.label = rowLabels[row].empty() ? tasks[t].text.c_str() : rowLabels[row].c_str();
      item.toggle = true;
      item.toggleChecked = tasks[t].done;
      if (topCount > 0 && static_cast<int>(row) == 0) item.sectionHeading = "Top 3";
      if (topCount > 0 && static_cast<int>(row) == topCount) item.sectionHeading = "Later";
    }
    rowItems.push_back(item);
  }
  if (tasks.empty()) {
    snprintf(headerText, sizeof(headerText), "Today");
  } else {
    snprintf(headerText, sizeof(headerText), "Today  %d/%d done", doneCount, static_cast<int>(tasks.size()));
  }
}

int MossPlannerActivity::rowOf(const int task) const {
  for (size_t row = 0; row < rowTask.size(); ++row) {
    if (rowTask[row] == task) return static_cast<int>(row);
  }
  return 0;
}

void MossPlannerActivity::persistAndRefresh() {
  rebuildRows();
  MossTaskStore::save(tasks);
  if (nav.selected >= listCount()) nav.selected = listCount() - 1;
  if (nav.selected < 0) nav.selected = 0;
  requestUpdate();
}

void MossPlannerActivity::setTop(const int task, const uint8_t slot) {
  if (task < 0 || task >= static_cast<int>(tasks.size()) || slot > MossTaskStore::TOP_SLOTS) return;
  if (slot == 0) {
    tasks[task].top = 0;
  } else {
    for (auto& other : tasks) {
      if (other.top == slot) other.top = 0;
    }
    tasks[task].top = slot;
  }
  MossTaskStore::compactTop(tasks);
  rebuildRows();
  nav.selected = rowOf(task);
  persistAndRefresh();
}

void MossPlannerActivity::deleteTask(const int task) {
  if (task < 0 || task >= static_cast<int>(tasks.size())) return;
  tasks.erase(tasks.begin() + task);
  MossTaskStore::compactTop(tasks);
  persistAndRefresh();
}

void MossPlannerActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  nav.selected = index;
  const int t = taskAt(index);
  if (t < 0) {
    app.clearTapFlash();
    openEditor(-1);
    return;
  }
  tasks[t].done = !tasks[t].done;
  // A checked task is a win; unchecking it the same day takes the win back.
  const std::string win = "Done: " + tasks[t].text;
  if (tasks[t].done) {
    MossWins::add(win);
  } else {
    MossWins::removeToday(win);
  }
  persistAndRefresh();
}

void MossPlannerActivity::onRowLongPress(const int index) {
  const int t = taskAt(index);
  if (t < 0) return;
  app.clearTapFlash();
  nav.selected = index;
  openTaskMenu(t);
}

void MossPlannerActivity::openTaskMenu(const int task) {
  int pinned = 0;
  for (const auto& other : tasks) pinned += other.top > 0 ? 1 : 0;
  const bool isTop = tasks[task].top > 0;
  const char* topOption = isTop                               ? "Move to Later"
                          : pinned < MossTaskStore::TOP_SLOTS ? "Add to Top 3"
                                                              : "Add to Top 3 (replaces 3)";
  const char* options[] = {topOption, "Edit", "Delete"};
  taskMenu.show("Task", tasks[task].text.c_str(), options, 3, 0, [this, task, isTop, pinned](const int choice) {
    if (task >= static_cast<int>(tasks.size())) return;
    if (choice == 0) {
      const uint8_t slot =
          isTop ? 0 : static_cast<uint8_t>(pinned < MossTaskStore::TOP_SLOTS ? pinned + 1 : MossTaskStore::TOP_SLOTS);
      setTop(task, slot);
    } else if (choice == 1) {
      openEditor(task);
    } else if (choice == 2) {
      deleteTask(task);
    }
  });
  requestUpdate();
}

void MossPlannerActivity::openWriting() {
  auto list = makeUniqueNoThrow<MossWriterListActivity>(renderer, mappedInput);
  if (!list) {
    LOG_ERR("MOSS", "OOM: writing list");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(list), [this](const ActivityResult&) { requestUpdate(); });
}

bool MossPlannerActivity::handleCustomInput() {
  if (MossPopup::input(taskMenu, mappedInput, [this] { requestUpdate(); })) return true;
  bleturner::TypedKey key;
  while (bleturner::popTypedKey(key)) {
    using S = bleturner::TypedSpecial;
    if (key.special == S::Tab) {
      openWriting();
      return true;
    }
    if (key.mods & CTRL_MASK) {
      if (key.ch == 'd' || key.ch == 'D') {
        openDump(true);
        return true;
      }
      if (key.ch == 'f' || key.ch == 'F') {
        openFocus();
        return true;
      }
      if (key.ch == 'r' || key.ch == 'R') {
        openRoutines();
        return true;
      }
      if (key.ch == 'e' || key.ch == 'E') {
        openMood();
        return true;
      }
      if (key.ch == 'w' || key.ch == 'W') {
        openWins();
        return true;
      }
      if (key.ch == 'b' || key.ch == 'B') {
        openWorlds();
        return true;
      }
      if (key.ch == 's' || key.ch == 'S') {
        openBackup();
        return true;
      }
      continue;  // other shortcuts are not text
    }
    if (key.ch >= '0' && key.ch <= '3') {
      // 1, 2, 3 put the selected task in that Top 3 slot; 0 moves it to Later.
      setTop(taskAt(nav.selected), static_cast<uint8_t>(key.ch - '0'));
      return true;
    }
    if (key.ch != 0 && key.ch != ' ') {
      app.clearTapFlash();
      openEditor(-1, std::string(1, key.ch));
      return true;
    }
    const int count = listCount();
    if (count == 0) continue;
    if (key.special == S::Up) {
      moveSelectionTo((nav.selected + count - 1) % count);
      requestUpdate();
    } else if (key.special == S::Down) {
      moveSelectionTo((nav.selected + 1) % count);
      requestUpdate();
    } else if (key.special == S::Right) {
      onRowLongPress(nav.selected);
      return true;
    } else if (key.special == S::Enter || key.ch == ' ') {
      activateIndex(nav.selected);
      return true;
    } else if (key.special == S::Delete) {
      deleteTask(taskAt(nav.selected));
      return true;
    }
  }
  return false;
}

// index -1 adds a new task (starting with `initial`); otherwise edits that task's text.
void MossPlannerActivity::openEditor(const int index, std::string initial) {
  const bool adding = index < 0;
  if (!adding) initial = tasks[index].text;
  auto editor = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, adding ? "New task" : "Edit task",
                                                         std::move(initial), MossTaskStore::MAX_TEXT, InputType::Text);
  if (!editor) {
    LOG_ERR("MOSS", "OOM: keyboard");
    return;
  }
  startActivityForResult(std::move(editor), [this, index, adding](const ActivityResult& result) {
    if (result.isCancelled) return;
    const auto& text = std::get<KeyboardResult>(result.data).text;
    if (text.empty()) return;
    if (adding) {
      tasks.push_back(MossTask{text, false, 0});
      rebuildRows();
      nav.selected = listCount() - 1;  // stay on "+ Add task" for quick entry
    } else if (index < static_cast<int>(tasks.size())) {
      tasks[index].text = text;
    }
    persistAndRefresh();
  });
}

#if FREEINK_CAP_TOUCH
void MossPlannerActivity::swipeDelete(const int index) {
  if (!canSwipeDelete(index)) return;
  closeSwipeDelete();
  nav.selected = index;
  deleteTask(taskAt(index));
}
#endif

void MossPlannerActivity::onBackButton() { activityManager.goHome(); }

void MossPlannerActivity::render(RenderLock&& lock) {
  if (taskMenu.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

// Without touch each icon carries the Ctrl key that opens it.
int16_t MossPlannerActivity::keyHeight() const { return mappedInput.hasTouch() ? 0 : KEY_LABEL_H; }

int16_t MossPlannerActivity::buttonHeight() const { return UITheme::shortScreen() ? 52 : 56; }

void MossPlannerActivity::buildScreen(UiScreen& screen) {
  const int16_t buttonH = buttonHeight();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
                  static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
                  static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height) + metrics.buttonHintsHeight),
                  static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  // Right column: Writing and a short summary. The list gets the rest.
  const fui::Rect body = screen.body();
  const auto panelW = static_cast<int16_t>(body.width * PANEL_PERCENT / 100);
  panel = fui::Rect{static_cast<int16_t>(body.right() - panelW), body.y, panelW, body.height};
  screen.insetContent(fui::Insets{0, static_cast<int16_t>(panelW + PANEL_GAP), 0, 0});

  const int cellW = (panel.width - 2 * PANEL_PAD - (GRID_COLUMNS - 1) * GRID_GAP) / GRID_COLUMNS;
  for (int i = 0; i < PANEL_BUTTONS; ++i) {
    const int col = static_cast<int>(i) % GRID_COLUMNS;
    const int row = static_cast<int>(i) / GRID_COLUMNS;
    fui::ButtonProps button;
    button.icon = fui::bitmapFromIcon(PANEL_ICONS[i].icon);
    button.action = ACTION_PANEL;
    button.value = PANEL_ICONS[i].which;
    screen.button(button, fui::Rect{static_cast<int16_t>(panel.x + PANEL_PAD + col * (cellW + GRID_GAP)),
                                    static_cast<int16_t>(panel.y + PANEL_PAD + row * (buttonH + GRID_GAP)),
                                    static_cast<int16_t>(cellW), static_cast<int16_t>(buttonH - keyHeight())});
  }

  fui::ListProps props;
  props.items = rowItems.data();
  props.count = static_cast<uint16_t>(rowItems.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch | fui::InputLongPress;
  syncListViewport(screen, props);
#if FREEINK_CAP_TOUCH
  configureSwipeDelete(screen, props);
#endif
  screen.list(props);
}

void MossPlannerActivity::drawFooter() {
  UiListActivity::drawFooter();
  if (panel.empty()) return;
  renderer.fillRect(panel.x - PANEL_GAP / 2, panel.y, 1, panel.height);
  const int left = panel.x + PANEL_PAD;
  const int width = panel.width - 2 * PANEL_PAD;
  if (keyHeight() > 0) {
    const int gridCell = (width - (GRID_COLUMNS - 1) * GRID_GAP) / GRID_COLUMNS;
    for (int i = 0; i < PANEL_BUTTONS; ++i) {
      const int centerX = left + static_cast<int>(i % GRID_COLUMNS) * (gridCell + GRID_GAP) + gridCell / 2;
      const int bottom =
          panel.y + PANEL_PAD + static_cast<int>(i / GRID_COLUMNS) * (buttonHeight() + GRID_GAP) + buttonHeight();
      renderer.drawText(SMALL_FONT_ID, centerX - renderer.getTextWidth(SMALL_FONT_ID, PANEL_ICONS[i].key) / 2,
                        bottom - KEY_LABEL_H, PANEL_ICONS[i].key);
    }
    const char* hint = "Hold Ctrl for these keys";
    renderer.drawText(SMALL_FONT_ID, left, panel.y + panel.height - renderer.getLineHeight(SMALL_FONT_ID), hint);
  }
  int y = panel.y + PANEL_PAD + GRID_ROWS * (buttonHeight() + GRID_GAP) + PANEL_PAD;
  renderer.fillRect(left, y, width, 1);
  y += PANEL_PAD + 4;

  // Stats as icon + number, two per row.
  const int textH = renderer.getLineHeight(UI_12_FONT_ID);
  const int rowH = std::max(textH, static_cast<int>(STAT_ICON)) + 10;
  const int cellW = width / 2;
  char topText[12];
  char laterText[12];
  char levelText[12];
  char routineText[12];
  snprintf(topText, sizeof(topText), "%d/%d", topDone, topCount);
  snprintf(laterText, sizeof(laterText), "%d", laterOpen);
  snprintf(levelText, sizeof(levelText), "Lv %d", focusStats.level);
  snprintf(routineText, sizeof(routineText), "%d/%d", routineDone, routineSteps);
  const struct {
    const freeink::Icon& icon;
    const char* text;
  } stats[] = {{icon_moss_top_20, topText},
               {icon_moss_later_20, laterText},
               {icon_moss_xp_20, levelText},
               {icon_moss_routines_20, routineText}};
  for (size_t i = 0; i < sizeof(stats) / sizeof(stats[0]); ++i) {
    const int x = left + static_cast<int>(i % 2) * cellW;
    const int rowY = y + static_cast<int>(i / 2) * rowH;
    if (rowY + rowH > panel.y + panel.height) return;
    drawPanelIcon(stats[i].icon, x, rowY + (textH - STAT_ICON) / 2);
    renderer.drawText(UI_12_FONT_ID, x + STAT_ICON + 6, rowY, stats[i].text, true, EpdFontFamily::BOLD);
  }
  y += 2 * rowH;

  // XP towards the next level, as a bar under the stats.
  constexpr int BAR_H = 8;
  if (y + BAR_H > panel.y + panel.height) return;
  renderer.drawRect(left, y, width, BAR_H);
  const int filled = (width - 4) * focusStats.xpInLevel / std::max(1, focusStats.xpForLevel);
  renderer.fillRect(left + 2, y + 2, filled, BAR_H - 4);
}

// Draws a 1-bpp Moss icon (bit 0 = ink) at its native size.
void MossPlannerActivity::drawPanelIcon(const freeink::Icon& icon, const int x, const int y) const {
  const int rowBytes = (icon.w + 7) / 8;
  for (int row = 0; row < icon.h; ++row) {
    for (int col = 0; col < icon.w; ++col) {
      if (((icon.bits[row * rowBytes + (col >> 3)] >> (7 - (col & 7))) & 1) == 0) renderer.drawPixel(x + col, y + row);
    }
  }
}
