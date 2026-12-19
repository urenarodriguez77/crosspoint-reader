#pragma once

#include <string>
#include <vector>

#include "MossRoutines.h"
#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"

// Routines: a list of routines with today's progress; tap one to check off its
// steps. Checks reset each day. Hold a routine or step to rename, move or
// delete it.
class MossRoutinesActivity final : public UiListActivity {
 public:
  MossRoutinesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void render(RenderLock&& lock) override;
  bool takesBluetoothTyping() const override { return true; }

 private:
  int listCount() const override { return static_cast<int>(rowItems.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
  void onBackButton() override;
  const char* headerTitle() const override { return headerText; }
  // Keyboard: arrows move, Enter opens or checks, typing adds a step, Esc goes back.
  bool handleCustomInput() override;

  bool inRoutine() const { return open >= 0 && open < static_cast<int>(routines.size()); }
  bool isChecked(const std::string& step) const;
  int doneCount(const MossRoutine& routine) const;
  void rebuildRows();
  void persist();
  void openRoutine(int index);
  void closeRoutine();
  void toggleStep(int step);
  // Opens the keyboard. `index` -1 adds; otherwise renames that routine or step.
  void askName(int index, std::string initial = {});
  void openMenu(int index);
  void removeAt(int index);
  void moveStep(int step, int by);

  std::vector<MossRoutine> routines;
  std::vector<std::string> checks;  // today's check-offs, as MossRoutines::key()
  std::string day;
  int open = -1;  // routine shown, or -1 for the list of routines
  std::vector<freeink::ui::ListItem> rowItems;
  std::vector<std::string> subtitles;
  std::string message;
  OptionPopup menu;
  char headerText[48] = "Routines";
};
