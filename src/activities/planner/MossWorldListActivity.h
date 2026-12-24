#pragma once

#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"

// Worlds: "+ New world" and the saved worlds. Hold a world to rename or delete it.
class MossWorldListActivity final : public UiListActivity {
 public:
  MossWorldListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void render(RenderLock&& lock) override;
  bool takesBluetoothTyping() const override { return true; }

 private:
  int listCount() const override { return static_cast<int>(rowItems.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
  const char* headerTitle() const override { return "Worlds"; }
  // Keyboard: arrows move, Enter opens, Delete shows the menu, typing names a new world.
  bool handleCustomInput() override;

  void reload(const std::string& select = {});
  void openWorld(const std::string& name);
  void askName(std::string initial);
  void askRename(const std::string& name);
  // Then opens the world when it was just made.
  void askGenre(const std::string& name, bool thenOpen);
  void openMenu(const std::string& name);

  std::vector<std::string> worlds;
  std::vector<freeink::ui::ListItem> rowItems;
  std::string message;      // last problem, shown under "+ New world"
  std::string nextMessage;  // shown by the next reload(), which holds the render lock
  OptionPopup menu;
};
