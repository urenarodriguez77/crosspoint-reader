#include "MossWinsActivity.h"

#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <Memory.h>

#include <cstdio>

#include "MappedInputManager.h"
#include "MossPopup.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

MossWinsActivity::MossWinsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("MossWins", renderer, mappedInput, /*wantsTouchLongPress=*/true) {}

void MossWinsActivity::onEnter() {
  UiListActivity::onEnter();
  reload();
  nav.selected = 0;
}

void MossWinsActivity::onExit() {
  menu.dismiss();
  UiListActivity::onExit();
}

void MossWinsActivity::reload() {
  MossWins::load(wins);
  const std::string today = MossWins::dateDaysAgo(0);
  const std::string yesterday = MossWins::dateDaysAgo(1);

  // Today's count, this week's count, and the streak of days with a win.
  int todayCount = 0;
  int weekCount = 0;
  int streak = 0;
  if (!today.empty()) {
    std::vector<std::string> week;
    for (int d = 0; d < 7; ++d) week.push_back(MossWins::dateDaysAgo(d));
    for (const auto& w : wins) {
      if (w.date == today) ++todayCount;
      for (const auto& day : week) weekCount += w.date == day ? 1 : 0;
    }
    // Today without a win yet does not break the streak.
    for (int d = todayCount > 0 ? 0 : 1; d < 366; ++d) {
      const std::string day = MossWins::dateDaysAgo(d);
      bool found = false;
      for (size_t i = wins.size(); i-- > 0 && !found;) found = wins[i].date == day;
      if (!found) break;
      ++streak;
    }
  }
  char text[96];
  snprintf(text, sizeof(text), "%d today  -  %d this week  -  %d-day streak", todayCount, weekCount, streak);
  summary = text;
  snprintf(headerText, sizeof(headerText), "Wins  %d today", todayCount);

  rowItems.clear();
  headings.clear();
  headings.reserve(wins.size());
  fui::ListItem add;
  add.label = "+ Add a win";
  add.subtitle = summary.c_str();
  add.bold = true;
  rowItems.push_back(add);
  std::string lastDate;
  for (size_t i = wins.size(); i-- > 0;) {
    fui::ListItem item;
    item.label = wins[i].text.c_str();
    if (wins[i].date != lastDate) {
      lastDate = wins[i].date;
      headings.push_back(lastDate == today ? "Today" : lastDate == yesterday ? "Yesterday" : lastDate);
      item.sectionHeading = headings.back().c_str();
    }
    rowItems.push_back(item);
  }
  // A tap reports the row's actionValue as its index.
  for (size_t i = 0; i < rowItems.size(); ++i) rowItems[i].actionValue = static_cast<int16_t>(i);
  if (nav.selected >= listCount()) nav.selected = listCount() - 1;
  requestUpdate();
}

void MossWinsActivity::askText(const int win, std::string initial) {
  if (win >= 0 && initial.empty()) initial = wins[win].text;
  auto editor = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, win < 0 ? "New win" : "Edit win",
                                                         std::move(initial), MossWins::MAX_TEXT, InputType::Text);
  if (!editor) return;
  app.clearTapFlash();
  startActivityForResult(std::move(editor), [this, win](const ActivityResult& result) {
    if (!result.isCancelled) {
      const std::string& text = std::get<KeyboardResult>(result.data).text;
      if (win < 0) {
        MossWins::add(text);
      } else if (win < static_cast<int>(wins.size()) && !text.empty()) {
        wins[win].text = text;
        MossWins::save(wins);
      }
    }
    reload();
  });
}

void MossWinsActivity::remove(const int win) {
  if (win < 0 || win >= static_cast<int>(wins.size())) return;
  wins.erase(wins.begin() + win);
  MossWins::save(wins);
  reload();
}

void MossWinsActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  nav.selected = index;
  if (index == 0) {
    askText(-1);
  } else {
    onRowLongPress(index);  // a tap on a win offers edit or delete too
  }
}

void MossWinsActivity::onRowLongPress(const int index) {
  const int win = winAt(index);
  if (win < 0 || win >= static_cast<int>(wins.size())) return;
  app.clearTapFlash();
  nav.selected = index;
  const char* options[] = {"Edit", "Delete"};
  menu.show("Win", wins[win].text.c_str(), options, 2, 0, [this, win](const int choice) {
    if (choice == 0) askText(win);
    if (choice == 1) remove(win);
  });
  requestUpdate();
}

bool MossWinsActivity::handleCustomInput() {
  if (MossPopup::input(menu, mappedInput, [this] { requestUpdate(); })) return true;
  bleturner::TypedKey key;
  while (bleturner::popTypedKey(key)) {
    using S = bleturner::TypedSpecial;
    const int count = listCount();
    if (key.mods & 0x11) continue;  // Ctrl shortcuts are not text
    if (key.special == S::Escape) {
      finish();
      return true;
    }
    if (key.special == S::Enter) {
      activateIndex(nav.selected);
      return true;
    }
    if (key.ch != 0 && key.ch != ' ') {
      askText(-1, std::string(1, key.ch));
      return true;
    }
    if (key.special == S::Up) {
      moveSelectionTo((nav.selected + count - 1) % count);
    } else if (key.special == S::Down) {
      moveSelectionTo((nav.selected + 1) % count);
    } else if (key.special == S::Delete) {
      remove(winAt(nav.selected));
      return true;
    }
  }
  return false;
}

void MossWinsActivity::render(RenderLock&& lock) {
  if (menu.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

void MossWinsActivity::buildScreen(UiScreen& screen) {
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
