#include "MossFocusActivity.h"

#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstdlib>

#include "MappedInputManager.h"
#include "MossFocusTimerActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

namespace {
constexpr int PRESETS[] = {15, 25, 45, 60};
constexpr int PRESET_COUNT = sizeof(PRESETS) / sizeof(PRESETS[0]);
constexpr int ROW_TASK = 0;
constexpr int ROW_FIRST_PRESET = 1;
constexpr int ROW_OTHER = ROW_FIRST_PRESET + PRESET_COUNT;
const char* const PRESET_LABELS[PRESET_COUNT] = {"15 minutes", "25 minutes", "45 minutes", "60 minutes"};
}  // namespace

MossFocusActivity::MossFocusActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string task)
    : UiListActivity("MossFocus", renderer, mappedInput), task(std::move(task)) {}

void MossFocusActivity::onEnter() {
  UiListActivity::onEnter();
  loadStats();
  nav.selected = ROW_FIRST_PRESET + 1;  // 25 minutes
}

void MossFocusActivity::loadStats() {
  stats = MossFocusLog::load();
  char text[96];
  snprintf(text, sizeof(text), "Level %d  -  %d of %d XP to level %d  -  %d h %d min focused", stats.level,
           stats.xpInLevel, stats.xpForLevel, stats.level + 1, stats.minutes / 60, stats.minutes % 60);
  summary = text;
  rebuildRows();
}

void MossFocusActivity::rebuildRows() {
  taskLabel = task.empty() ? "Focus on: (tap to name a task)" : "Focus on: " + task;
  rowItems.clear();
  rowItems.reserve(ROW_OTHER + 1);
  fui::ListItem taskRow;
  taskRow.label = taskLabel.c_str();
  taskRow.subtitle = summary.c_str();
  rowItems.push_back(taskRow);
  for (int i = 0; i < PRESET_COUNT; ++i) {
    fui::ListItem item;
    item.label = PRESET_LABELS[i];
    item.actionValue = static_cast<int16_t>(ROW_FIRST_PRESET + i);
    item.bold = true;
    if (i == 0) item.sectionHeading = "How long?";
    rowItems.push_back(item);
  }
  fui::ListItem other;
  other.label = "Other time...";
  other.actionValue = ROW_OTHER;
  rowItems.push_back(other);
  requestUpdate();
}

void MossFocusActivity::start(const int minutes) {
  lastMinutes = minutes;
  auto timer = makeUniqueNoThrow<MossFocusTimerActivity>(renderer, mappedInput, task, minutes);
  if (!timer) {
    LOG_ERR("MOSS", "OOM: focus timer");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(timer), [this](const ActivityResult&) {
    // Back on the prompt with fresh XP, ready for another block.
    loadStats();
  });
}

void MossFocusActivity::editTask() {
  auto editor = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "Focus on", task, 200, InputType::Text);
  if (!editor) return;
  app.clearTapFlash();
  startActivityForResult(std::move(editor), [this](const ActivityResult& result) {
    if (!result.isCancelled) task = std::get<KeyboardResult>(result.data).text;
    rebuildRows();
  });
}

void MossFocusActivity::askMinutes() {
  auto editor = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "Minutes (1 to 180)",
                                                         std::to_string(lastMinutes), 3, InputType::Text);
  if (!editor) return;
  app.clearTapFlash();
  startActivityForResult(std::move(editor), [this](const ActivityResult& result) {
    if (result.isCancelled) return rebuildRows();
    const int minutes = atoi(std::get<KeyboardResult>(result.data).text.c_str());
    if (minutes < MossFocusLog::MIN_MINUTES || minutes > MossFocusLog::MAX_MINUTES) {
      summary = "Pick a time from 1 to 180 minutes.";
      return rebuildRows();
    }
    start(minutes);
  });
}

void MossFocusActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  nav.selected = index;
  if (index == ROW_TASK) {
    editTask();
  } else if (index == ROW_OTHER) {
    askMinutes();
  } else {
    start(PRESETS[index - ROW_FIRST_PRESET]);
  }
}

bool MossFocusActivity::handleCustomInput() {
  bleturner::TypedKey key;
  while (bleturner::popTypedKey(key)) {
    using S = bleturner::TypedSpecial;
    const int count = listCount();
    if (key.special == S::Escape) {
      finish();
      return true;
    } else if (key.special == S::Up) {
      moveSelectionTo((nav.selected + count - 1) % count);
    } else if (key.special == S::Down) {
      moveSelectionTo((nav.selected + 1) % count);
    } else if (key.special == S::Enter || key.ch == ' ') {
      activateIndex(nav.selected);
      return true;
    }
  }
  return false;
}

void MossFocusActivity::buildScreen(UiScreen& screen) {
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
  props.inputMask = fui::InputTouch;
  syncListViewport(screen, props);
  screen.list(props);
}
