#pragma once

#include <string>
#include <vector>

#include "MossFocusLog.h"
#include "activities/UiListActivity.h"

// Focus prompt: what to focus on, then how long. Picking a time starts the
// timer. The first row shows level and XP, or what the last block earned.
class MossFocusActivity final : public UiListActivity {
 public:
  MossFocusActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string task);

  void onEnter() override;
  bool takesBluetoothTyping() const override { return true; }

 private:
  int listCount() const override { return static_cast<int>(rowItems.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override { return "Focus"; }
  // Keyboard: arrows move, Enter picks, Esc leaves.
  bool handleCustomInput() override;

  void loadStats();
  void rebuildRows();
  void editTask();
  void askMinutes();
  void start(int minutes);

  std::string task;
  MossFocusLog::Stats stats;
  std::vector<freeink::ui::ListItem> rowItems;
  std::string taskLabel;
  std::string summary;
  int lastMinutes = 25;
};
