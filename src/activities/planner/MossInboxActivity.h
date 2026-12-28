#pragma once

#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"

// Brain dump inbox: "+ Add thoughts", then each thought waiting to be sorted.
// Tap a thought to add it to your tasks or Top 3, edit it, or delete it.
class MossInboxActivity final : public UiListActivity {
 public:
  MossInboxActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void render(RenderLock&& lock) override;
  bool takesBluetoothTyping() const override { return true; }

 private:
  int listCount() const override { return static_cast<int>(rowItems.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override { return headerText; }
  // Keyboard: arrows move, Enter opens the menu, Ctrl+T adds to tasks, Ctrl+P
  // to Top 3, Delete removes, any other key starts typing new thoughts.
  bool handleCustomInput() override;

  void reload();
  void openDump(std::string initial = {});
  void openMenu(int item);
  void toTasks(int item, bool toTop);
  void remove(int item);
  void edit(int item);

  std::vector<std::string> items;
  std::vector<freeink::ui::ListItem> rowItems;
  OptionPopup menu;
  std::string message;  // last action, shown under "+ Add thoughts"
  char headerText[40] = "Brain dump";
};
