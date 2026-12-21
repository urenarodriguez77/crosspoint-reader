#pragma once

#include <string>
#include <vector>

#include "MossWins.h"
#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"

// Wins list: "+ Add a win" with today's count and streak, then every win,
// newest first, under a heading per day. Hold a win to edit or delete it.
class MossWinsActivity final : public UiListActivity {
 public:
  MossWinsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void render(RenderLock&& lock) override;
  bool takesBluetoothTyping() const override { return true; }

 private:
  int listCount() const override { return static_cast<int>(rowItems.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
  const char* headerTitle() const override { return headerText; }
  // Keyboard: arrows move, typing starts a new win, Delete removes, Esc leaves.
  bool handleCustomInput() override;

  // Row 0 is "+ Add a win"; row r > 0 shows wins[winAt(r)].
  int winAt(int row) const { return row > 0 ? static_cast<int>(wins.size()) - row : -1; }
  void reload();
  void askText(int win, std::string initial = {});
  void remove(int win);

  std::vector<MossWins::Win> wins;  // oldest first, as in the file
  std::vector<freeink::ui::ListItem> rowItems;
  std::vector<std::string> headings;
  std::string summary;
  OptionPopup menu;
  char headerText[48] = "Wins";
};
