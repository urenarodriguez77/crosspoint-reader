#include "MossPlannerActivity.h"

#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>

#include "MappedInputManager.h"
#include "MossOrientation.h"
#include "MossWriterListActivity.h"
#include "activities/ActivityManager.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

namespace {
constexpr const char* ADD_LABEL = "+ Add task";
}  // namespace

MossPlannerActivity::MossPlannerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("MossPlanner", renderer, mappedInput, /*wantsTouchLongPress=*/true) {}

void MossPlannerActivity::onEnter() {
  MossOrientation::enter(renderer);
  UiListActivity::onEnter();
  MossTaskStore::load(tasks);
  rebuildRows();
  // Start on the first open task so the next thing to do is already selected.
  nav.selected = 0;
  for (size_t i = 0; i < tasks.size(); ++i) {
    if (!tasks[i].done) {
      nav.selected = static_cast<int>(i);
      break;
    }
  }
}

void MossPlannerActivity::onExit() {
  UiListActivity::onExit();
  MossOrientation::leave(renderer);
}

void MossPlannerActivity::rebuildRows() {
  rowItems.clear();
  rowItems.reserve(tasks.size() + 1);
  int doneCount = 0;
  for (size_t i = 0; i < tasks.size(); ++i) {
    fui::ListItem item;
    item.label = tasks[i].text.c_str();
    item.toggle = true;
    item.toggleChecked = tasks[i].done;
    item.actionValue = static_cast<int16_t>(i);
    rowItems.push_back(item);
    if (tasks[i].done) ++doneCount;
  }
  if (tasks.size() < MossTaskStore::MAX_TASKS) {
    fui::ListItem add;
    add.label = ADD_LABEL;
    add.bold = true;
    add.actionValue = static_cast<int16_t>(tasks.size());
    rowItems.push_back(add);
  }
  fui::ListItem writing;
  writing.label = "Writing";
  writing.subtitle = "A quiet page for your keyboard";
  writing.bold = true;
  writing.actionValue = static_cast<int16_t>(rowItems.size());
  rowItems.push_back(writing);
  if (tasks.empty()) {
    snprintf(headerText, sizeof(headerText), "Moss");
  } else {
    snprintf(headerText, sizeof(headerText), "Moss  %d/%d done", doneCount, static_cast<int>(tasks.size()));
  }
}

void MossPlannerActivity::persistAndRefresh() {
  rebuildRows();
  MossTaskStore::save(tasks);
  if (nav.selected >= listCount()) nav.selected = listCount() - 1;
  if (nav.selected < 0) nav.selected = 0;
  requestUpdate();
}

void MossPlannerActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  nav.selected = index;
  if (isWritingRow(index)) {
    openWriting();
    return;
  }
  if (isAddRow(index)) {
    app.clearTapFlash();
    openEditor(-1);
    return;
  }
  tasks[index].done = !tasks[index].done;
  persistAndRefresh();
}

void MossPlannerActivity::onRowLongPress(const int index) {
  if (index < 0 || index >= static_cast<int>(tasks.size())) return;
  app.clearTapFlash();
  nav.selected = index;
  openEditor(index);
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
  bleturner::TypedKey key;
  while (bleturner::popTypedKey(key)) {
    using S = bleturner::TypedSpecial;
    if (key.special == S::Tab) {
      openWriting();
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
      tasks.push_back(MossTask{text, false});
      nav.selected = static_cast<int>(tasks.size());  // stay on "+ Add task" for quick entry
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
  tasks.erase(tasks.begin() + index);
  nav.selected = index;
  persistAndRefresh();
}
#endif

void MossPlannerActivity::onBackButton() { activityManager.goHome(); }

void MossPlannerActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
                  static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
                  static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height) + metrics.buttonHintsHeight),
                  static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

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
