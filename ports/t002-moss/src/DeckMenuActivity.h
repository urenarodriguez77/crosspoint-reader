#pragma once

#include <vector>

#include "activities/UiListActivity.h"

// The MENU key: settings of the deck itself. On the X4 they live in the reader's Settings.
class DeckMenuActivity final : public UiListActivity {
 public:
  // `pairFirst` goes straight on to the keyboard screen, for a deck without a keyboard.
  DeckMenuActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const bool pairFirst = false)
      : UiListActivity("DeckMenu", renderer, mappedInput), pairFirst(pairFirst) {}

  void onEnter() override;
  void onExit() override;
  static bool isOpen();
  // The keyboard screen is in front; it runs the radio itself.
  static bool isPairing();
  // True once after "Sleep now" was picked.
  static bool takeSleepRequest();

 private:
  int listCount() const override { return static_cast<int>(rowItems.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override { return "Deck"; }
  void rebuildRows();

  bool pairFirst;
  std::vector<freeink::ui::ListItem> rowItems;
};
