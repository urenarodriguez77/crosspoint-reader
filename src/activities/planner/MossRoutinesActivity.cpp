#include "MossRoutinesActivity.h"

#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>

#include "MappedInputManager.h"
#include "MossPopup.h"
#include "MossWins.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

MossRoutinesActivity::MossRoutinesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("MossRoutines", renderer, mappedInput, /*wantsTouchLongPress=*/true) {}

void MossRoutinesActivity::onEnter() {
  UiListActivity::onEnter();
  MossRoutines::load(routines);
  day = MossRoutines::today();
  MossRoutines::loadChecks(day, checks);
  rebuildRows();
  nav.selected = 0;
}

void MossRoutinesActivity::onExit() {
  menu.dismiss();
  UiListActivity::onExit();
}

bool MossRoutinesActivity::isChecked(const std::string& step) const {
  const std::string k = MossRoutines::key(routines[open].name, step);
  return std::find(checks.begin(), checks.end(), k) != checks.end();
}

int MossRoutinesActivity::doneCount(const MossRoutine& routine) const {
  int done = 0;
  for (const auto& step : routine.steps) {
    if (std::find(checks.begin(), checks.end(), MossRoutines::key(routine.name, step)) != checks.end()) ++done;
  }
  return done;
}

// Rows in the list view: routines, then "+ New routine".
// Rows in a routine: steps, "+ Add step", then "Uncheck all".
void MossRoutinesActivity::rebuildRows() {
  rowItems.clear();
  subtitles.clear();
  const bool noClock = day == "no-date";
  if (!inRoutine()) {
    open = -1;
    subtitles.reserve(routines.size());
    for (size_t i = 0; i < routines.size(); ++i) {
      const auto& r = routines[i];
      const int done = doneCount(r);
      char text[48];
      if (!r.steps.empty() && done == static_cast<int>(r.steps.size())) {
        snprintf(text, sizeof(text), "All %d done today", done);
      } else {
        snprintf(text, sizeof(text), "%d of %d done today", done, static_cast<int>(r.steps.size()));
      }
      subtitles.emplace_back(text);
    }
    for (size_t i = 0; i < routines.size(); ++i) {
      fui::ListItem item;
      item.label = routines[i].name.c_str();
      item.subtitle = subtitles[i].c_str();
      item.bold = true;
      rowItems.push_back(item);
    }
    fui::ListItem add;
    add.label = "+ New routine";
    add.subtitle = !message.empty()         ? message.c_str()
                   : noClock                ? "Clock not set: checks will not reset by day. Sync once to set it."
                   : mappedInput.hasTouch() ? "Hold a routine to rename or delete it"
                                            : "Right arrow: rename or delete";
    rowItems.push_back(add);
    snprintf(headerText, sizeof(headerText), "Routines");
  } else {
    const auto& r = routines[open];
    for (size_t i = 0; i < r.steps.size(); ++i) {
      fui::ListItem item;
      item.label = r.steps[i].c_str();
      item.toggle = true;
      item.toggleChecked = isChecked(r.steps[i]);
      rowItems.push_back(item);
    }
    fui::ListItem add;
    add.label = "+ Add step";
    add.subtitle = !message.empty()         ? message.c_str()
                   : mappedInput.hasTouch() ? "Hold a step to edit, move or delete it"
                                            : "Right arrow: edit, move or delete";
    rowItems.push_back(add);
    fui::ListItem clear;
    clear.label = "Uncheck all";
    rowItems.push_back(clear);
    const int done = doneCount(r);
    if (!r.steps.empty() && done == static_cast<int>(r.steps.size())) {
      snprintf(headerText, sizeof(headerText), "%.30s  -  all done!", r.name.c_str());
    } else {
      snprintf(headerText, sizeof(headerText), "%.30s  %d/%d", r.name.c_str(), done, static_cast<int>(r.steps.size()));
    }
  }
  // A tap reports the row's actionValue as its index.
  for (size_t i = 0; i < rowItems.size(); ++i) rowItems[i].actionValue = static_cast<int16_t>(i);
  if (nav.selected >= listCount()) nav.selected = listCount() - 1;
  if (nav.selected < 0) nav.selected = 0;
  requestUpdate();
}

void MossRoutinesActivity::persist() {
  if (!MossRoutines::save(routines)) message = "Could not save to the SD card.";
  rebuildRows();
}

void MossRoutinesActivity::openRoutine(const int index) {
  open = index;
  message.clear();
  nav.selected = 0;
  // Start on the first unchecked step.
  for (size_t i = 0; i < routines[index].steps.size(); ++i) {
    if (!isChecked(routines[index].steps[i])) {
      nav.selected = static_cast<int>(i);
      break;
    }
  }
  rebuildRows();
}

void MossRoutinesActivity::closeRoutine() {
  const int was = open;
  open = -1;
  message.clear();
  nav.selected = was;
  rebuildRows();
}

void MossRoutinesActivity::onBackButton() {
  if (inRoutine()) {
    closeRoutine();
  } else {
    finish();
  }
}

void MossRoutinesActivity::toggleStep(const int step) {
  const auto& r = routines[open];
  const std::string& name = r.steps[step];
  const bool on = !isChecked(name);
  if (!MossRoutines::setChecked(day, r.name, name, on)) {
    message = "Could not save the check.";
  } else {
    message.clear();
    MossRoutines::loadChecks(day, checks);
    if (on && doneCount(r) == static_cast<int>(r.steps.size())) MossWins::add("Finished " + r.name + " routine");
  }
  // Move on to the next unchecked step, like working down a list.
  if (on) {
    for (size_t i = step + 1; i < r.steps.size(); ++i) {
      if (!isChecked(r.steps[i])) {
        nav.selected = static_cast<int>(i);
        break;
      }
    }
  }
  rebuildRows();
}

void MossRoutinesActivity::askName(const int index, std::string initial) {
  const bool steps = inRoutine();
  const char* title = steps ? (index < 0 ? "New step" : "Edit step") : (index < 0 ? "New routine" : "Rename routine");
  if (index >= 0 && initial.empty()) initial = steps ? routines[open].steps[index] : routines[index].name;
  auto editor = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, title, std::move(initial),
                                                         MossRoutines::MAX_TEXT, InputType::Text);
  if (!editor) return;
  app.clearTapFlash();
  startActivityForResult(std::move(editor), [this, index, steps](const ActivityResult& result) {
    if (result.isCancelled || steps != inRoutine()) return rebuildRows();
    const std::string text = MossRoutines::clean(std::get<KeyboardResult>(result.data).text);
    if (text.empty()) return rebuildRows();
    if (steps) {
      auto& list = routines[open].steps;
      if (index < 0) {
        if (list.size() >= MossRoutines::MAX_STEPS) {
          message = "This routine is full.";
          return rebuildRows();
        }
        list.push_back(text);
        nav.selected = static_cast<int>(list.size());  // stay on "+ Add step"
      } else if (index < static_cast<int>(list.size())) {
        // Keep today's check on a renamed step.
        if (isChecked(list[index])) {
          MossRoutines::setChecked(day, routines[open].name, list[index], false);
          MossRoutines::setChecked(day, routines[open].name, text, true);
          MossRoutines::loadChecks(day, checks);
        }
        list[index] = text;
      }
    } else if (index < 0) {
      if (routines.size() >= MossRoutines::MAX_ROUTINES) {
        message = "You have the most routines Moss keeps.";
        return rebuildRows();
      }
      routines.push_back({text, {}});
      persist();
      openRoutine(static_cast<int>(routines.size()) - 1);
      return;
    } else if (index < static_cast<int>(routines.size())) {
      // Keep today's checks under the new name.
      const std::string oldName = routines[index].name;
      for (const auto& step : routines[index].steps) {
        const std::string k = MossRoutines::key(oldName, step);
        if (std::find(checks.begin(), checks.end(), k) == checks.end()) continue;
        MossRoutines::setChecked(day, text, step, true);
      }
      MossRoutines::clearRoutine(day, oldName);
      MossRoutines::loadChecks(day, checks);
      routines[index].name = text;
    }
    persist();
  });
}

void MossRoutinesActivity::removeAt(const int index) {
  if (inRoutine()) {
    auto& list = routines[open].steps;
    if (index < 0 || index >= static_cast<int>(list.size())) return;
    list.erase(list.begin() + index);
  } else {
    if (index < 0 || index >= static_cast<int>(routines.size())) return;
    routines.erase(routines.begin() + index);
  }
  persist();
}

void MossRoutinesActivity::moveStep(const int step, const int by) {
  auto& list = routines[open].steps;
  const int to = step + by;
  if (to < 0 || to >= static_cast<int>(list.size())) return;
  std::swap(list[step], list[to]);
  nav.selected = to;
  persist();
}

void MossRoutinesActivity::openMenu(const int index) {
  app.clearTapFlash();
  nav.selected = index;
  if (inRoutine()) {
    if (index >= static_cast<int>(routines[open].steps.size())) return;
    const char* options[] = {"Edit", "Move up", "Move down", "Delete"};
    menu.show("Step", routines[open].steps[index].c_str(), options, 4, 0, [this, index](const int choice) {
      if (choice == 0) askName(index);
      if (choice == 1) moveStep(index, -1);
      if (choice == 2) moveStep(index, 1);
      if (choice == 3) removeAt(index);
    });
  } else {
    if (index >= static_cast<int>(routines.size())) return;
    const char* options[] = {"Rename", "Delete"};
    menu.show("Routine", routines[index].name.c_str(), options, 2, 0, [this, index](const int choice) {
      if (choice == 0) askName(index);
      if (choice == 1) removeAt(index);
    });
  }
  requestUpdate();
}

void MossRoutinesActivity::onRowLongPress(const int index) { openMenu(index); }

void MossRoutinesActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  nav.selected = index;
  if (!inRoutine()) {
    if (index < static_cast<int>(routines.size())) {
      openRoutine(index);
    } else {
      askName(-1);
    }
    return;
  }
  const int steps = static_cast<int>(routines[open].steps.size());
  if (index < steps) {
    toggleStep(index);
  } else if (index == steps) {
    askName(-1);
  } else {
    if (!MossRoutines::clearRoutine(day, routines[open].name)) message = "Could not save.";
    MossRoutines::loadChecks(day, checks);
    nav.selected = 0;
    rebuildRows();
  }
}

bool MossRoutinesActivity::handleCustomInput() {
  if (MossPopup::input(menu, mappedInput, [this] { requestUpdate(); })) return true;
  bleturner::TypedKey key;
  while (bleturner::popTypedKey(key)) {
    using S = bleturner::TypedSpecial;
    const int count = listCount();
    if (key.mods & 0x11) continue;  // Ctrl shortcuts are not text
    if (key.special == S::Escape) {
      onBackButton();
      return true;
    }
    if (key.special == S::Enter || key.ch == ' ') {
      activateIndex(nav.selected);
      return true;
    }
    if (key.ch != 0) {
      askName(-1, std::string(1, key.ch));  // typing adds a step (or a routine)
      return true;
    }
    if (key.special == S::Up) {
      moveSelectionTo((nav.selected + count - 1) % count);
    } else if (key.special == S::Down) {
      moveSelectionTo((nav.selected + 1) % count);
    } else if (key.special == S::Right) {
      openMenu(nav.selected);
      return true;
    }
  }
  return false;
}

void MossRoutinesActivity::render(RenderLock&& lock) {
  if (menu.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

void MossRoutinesActivity::buildScreen(UiScreen& screen) {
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
  screen.list(props);
}
