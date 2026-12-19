#include "MossPlannerActivity.h"

#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "MappedInputManager.h"
#include "MossDumpActivity.h"
#include "MossFocusActivity.h"
#include "MossFocusLog.h"
#include "MossInboxActivity.h"
#include "MossOrientation.h"
#include "MossRoutines.h"
#include "MossRoutinesActivity.h"
#include "MossSyncActivity.h"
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
constexpr int16_t BUTTON_H = 42;
constexpr int BUTTON_COUNT = 5;
constexpr uint8_t CTRL_MASK = 0x11;  // left or right Ctrl in HID modifier bits
}  // namespace

MossPlannerActivity::MossPlannerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("MossPlanner", renderer, mappedInput, /*wantsTouchLongPress=*/true) {}

void MossPlannerActivity::onEnter() {
  MossOrientation::enter(renderer);
  UiListActivity::onEnter();
  app.on(ACTION_WRITING, &MossPlannerActivity::writingTrampoline, this);
  app.on(ACTION_BACKUP, &MossPlannerActivity::backupTrampoline, this);
  app.on(ACTION_DUMP, &MossPlannerActivity::dumpTrampoline, this);
  app.on(ACTION_FOCUS, &MossPlannerActivity::focusTrampoline, this);
  app.on(ACTION_ROUTINES, &MossPlannerActivity::routinesTrampoline, this);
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

void MossPlannerActivity::writingTrampoline(const fui::ActionEvent&, void* user) {
  static_cast<MossPlannerActivity*>(user)->openWriting();
}

void MossPlannerActivity::backupTrampoline(const fui::ActionEvent&, void* user) {
  static_cast<MossPlannerActivity*>(user)->openBackup();
}

void MossPlannerActivity::dumpTrampoline(const fui::ActionEvent&, void* user) {
  static_cast<MossPlannerActivity*>(user)->openDump(false);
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

void MossPlannerActivity::routinesTrampoline(const fui::ActionEvent&, void* user) {
  static_cast<MossPlannerActivity*>(user)->openRoutines();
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

void MossPlannerActivity::focusTrampoline(const fui::ActionEvent&, void* user) {
  static_cast<MossPlannerActivity*>(user)->openFocus();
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
  if (taskMenu.handleInput(mappedInput, [this] { requestUpdate(); })) return true;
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

void MossPlannerActivity::buildScreen(UiScreen& screen) {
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

  const auto buttonX = static_cast<int16_t>(panel.x + PANEL_PAD);
  const auto buttonW = static_cast<int16_t>(panel.width - 2 * PANEL_PAD);
  fui::ButtonProps writing;
  writing.label = "Writing";
  writing.action = ACTION_WRITING;
  screen.button(writing, fui::Rect{buttonX, static_cast<int16_t>(panel.y + PANEL_PAD), buttonW, BUTTON_H});
  fui::ButtonProps backup;
  backup.label = "Google sync";
  backup.action = ACTION_BACKUP;
  screen.button(backup,
                fui::Rect{buttonX, static_cast<int16_t>(panel.y + 2 * PANEL_PAD + BUTTON_H), buttonW, BUTTON_H});
  fui::ButtonProps dump;
  dump.label = "Brain dump";
  dump.action = ACTION_DUMP;
  screen.button(dump,
                fui::Rect{buttonX, static_cast<int16_t>(panel.y + 3 * PANEL_PAD + 2 * BUTTON_H), buttonW, BUTTON_H});
  fui::ButtonProps focus;
  focus.label = "Focus";
  focus.action = ACTION_FOCUS;
  screen.button(focus,
                fui::Rect{buttonX, static_cast<int16_t>(panel.y + 4 * PANEL_PAD + 3 * BUTTON_H), buttonW, BUTTON_H});
  fui::ButtonProps routinesButton;
  routinesButton.label = "Routines";
  routinesButton.action = ACTION_ROUTINES;
  screen.button(routinesButton,
                fui::Rect{buttonX, static_cast<int16_t>(panel.y + 5 * PANEL_PAD + 4 * BUTTON_H), buttonW, BUTTON_H});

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
  // Divider and summary under the buttons.
  renderer.fillRect(panel.x - PANEL_GAP / 2, panel.y, 1, panel.height);
  const int x = panel.x + PANEL_PAD;
  int y = panel.y + BUTTON_COUNT * (PANEL_PAD + BUTTON_H) + 2 * PANEL_PAD;
  const int bottom = panel.y + panel.height;
  // Each line is drawn only if it fits above the bottom of the panel.
  auto addLine = [&](const int font, const char* text, const EpdFontFamily::Style style, const int gap) {
    const int h = renderer.getLineHeight(font);
    if (y + h > bottom) return false;
    renderer.drawText(font, x, y, text, true, style);
    y += h + gap;
    return true;
  };
  char line[48];
  if (topCount > 0) {
    snprintf(line, sizeof(line), "Top 3: %d of %d done", topDone, topCount);
  } else {
    snprintf(line, sizeof(line), "No Top 3 yet");
  }
  if (!addLine(UI_12_FONT_ID, line, EpdFontFamily::BOLD, 4)) return;
  snprintf(line, sizeof(line), "Later: %d open", laterOpen);
  if (!addLine(UI_12_FONT_ID, line, EpdFontFamily::REGULAR, 4)) return;
  snprintf(line, sizeof(line), "Level %d  -  %d/%d XP", focusStats.level, focusStats.xpInLevel, focusStats.xpForLevel);
  if (!addLine(UI_12_FONT_ID, line, EpdFontFamily::REGULAR, 4)) return;
  if (routineSteps > 0) {
    snprintf(line, sizeof(line), "Routines: %d of %d today", routineDone, routineSteps);
    if (!addLine(UI_12_FONT_ID, line, EpdFontFamily::REGULAR, 4)) return;
  }
  y += renderer.getLineHeight(UI_12_FONT_ID);
  if (y + 2 * renderer.getLineHeight(SMALL_FONT_ID) > bottom) return;  // the hint shows whole or not at all
  addLine(SMALL_FONT_ID, "Hold a task for Top 3,", EpdFontFamily::REGULAR, 0);
  addLine(SMALL_FONT_ID, "edit or delete.", EpdFontFamily::REGULAR, 0);
}
