#include "DeckMenuActivity.h"

#include <GfxRenderer.h>
#include <Memory.h>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/planner/MossOrientation.h"
#include "activities/settings/BleSettingsActivity.h"
#include "activities/settings/TimezonePickerActivity.h"
#include "components/UITheme.h"
#include "util/Timezones.h"

namespace fui = freeink::ui;

namespace {
enum Row { ROW_SLEEP, ROW_KEYBOARD, ROW_TIMEZONE, ROW_TURN };
bool sleepRequested = false;
bool menuOpen = false;
bool pairing = false;
}  // namespace

bool DeckMenuActivity::takeSleepRequest() {
  const bool asked = sleepRequested;
  sleepRequested = false;
  return asked;
}

bool DeckMenuActivity::isOpen() { return menuOpen; }
bool DeckMenuActivity::isPairing() { return pairing; }

void DeckMenuActivity::onExit() {
  menuOpen = false;
  pairing = false;
  UiListActivity::onExit();
}

void DeckMenuActivity::onEnter() {
  menuOpen = true;
  rebuildRows();
  UiListActivity::onEnter();
  if (pairFirst) activateIndex(ROW_KEYBOARD);
}

void DeckMenuActivity::rebuildRows() {
  rowItems.assign(4, fui::ListItem{});
  rowItems[ROW_SLEEP].label = "Sleep now";
  rowItems[ROW_KEYBOARD].label = "Bluetooth keyboard";
  rowItems[ROW_TIMEZONE].label = "Time zone";
  rowItems[ROW_TIMEZONE].value = timezones::table()[timezones::activeIndex()].name;
  rowItems[ROW_TURN].label = "Turn the picture over";
}

void DeckMenuActivity::activateIndex(const int index) {
  nav.selected = index;
  std::unique_ptr<Activity> next;
  switch (index) {
    case ROW_SLEEP:
      sleepRequested = true;
      finish();
      return;
    case ROW_KEYBOARD:
      next = makeUniqueNoThrow<BleSettingsActivity>(renderer, mappedInput);
      break;
    case ROW_TIMEZONE:
      next = makeUniqueNoThrow<TimezonePickerActivity>(renderer, mappedInput);
      break;
    case ROW_TURN: {
      using O = CrossPointSettings::ORIENTATION;
      SETTINGS.orientation = SETTINGS.orientation == O::LANDSCAPE_CW ? O::LANDSCAPE_CCW : O::LANDSCAPE_CW;
      SETTINGS.saveToFile();
      RenderLock lock(*this);
      MossOrientation::enter(renderer);
      lock.unlock();
      requestUpdate();
      return;
    }
    default:
      return;
  }
  if (!next) return;
  pairing = index == ROW_KEYBOARD;
  startActivityForResult(std::move(next), [this](const ActivityResult&) {
    pairing = false;
    rebuildRows();
  });
}

void DeckMenuActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  fui::ListProps props;
  props.items = rowItems.data();
  props.count = static_cast<uint16_t>(rowItems.size());
  props.action = ACTION_ROW;
  syncListViewport(screen, props);
  screen.list(props);
}
