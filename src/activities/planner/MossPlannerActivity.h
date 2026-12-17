#pragma once

#include <vector>

#include "MossTaskStore.h"
#include "activities/UiListActivity.h"

// Moss planner: today's task list. Tap (or Select) a task to check it
// off, tap "+ Add task" to type a new one, long-press a task to edit it, and
// swipe a task sideways to delete it. Tasks live in /moss/tasks.txt.
class MossPlannerActivity final : public UiListActivity {
 public:
  MossPlannerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;

 private:
  int listCount() const override { return static_cast<int>(rowItems.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
  const char* headerTitle() const override { return headerText; }
  void onBackButton() override;
  bool takesBluetoothTyping() const override { return true; }
  // Bluetooth keyboard: arrows move, Enter checks off, typing starts a new task, Tab opens writing.
  bool handleCustomInput() override;
#if FREEINK_CAP_TOUCH
  bool canSwipeDelete(int index) const override { return index >= 0 && index < static_cast<int>(tasks.size()); }
  void swipeDelete(int index) override;
#endif

  bool isAddRow(int index) const {
    return index == static_cast<int>(tasks.size()) && tasks.size() < MossTaskStore::MAX_TASKS;
  }
  bool isWritingRow(int index) const { return index == listCount() - 1; }
  void openWriting();
  void openEditor(int index, std::string initial = {});
  void persistAndRefresh();
  void rebuildRows();

  std::vector<MossTask> tasks;
  // Rows point into `tasks`; rebuilt whenever `tasks` changes.
  std::vector<freeink::ui::ListItem> rowItems;
  char headerText[40] = "Moss";
};
