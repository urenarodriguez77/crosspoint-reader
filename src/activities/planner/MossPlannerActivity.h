#pragma once

#include <string>
#include <vector>

#include "Icon.h"
#include "MossFocusLog.h"
#include "MossTaskStore.h"
#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"

// Moss Today: the task list with a Top 3 pinned at the top, held in landscape.
// Tap (or Select) a task to check it off, long-press it for Top 3 / Edit /
// Delete, swipe it sideways to delete it. The right column has Writing and a
// summary. Tasks live in /moss/tasks.txt.
class MossPlannerActivity final : public UiListActivity {
 public:
  MossPlannerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void render(RenderLock&& lock) override;

 private:
  int listCount() const override { return static_cast<int>(rowItems.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
  const char* headerTitle() const override { return headerText; }
  void onBackButton() override;
  bool takesBluetoothTyping() const override { return true; }
  // Bluetooth keyboard: arrows move, Enter checks off, typing starts a new task, Tab opens writing,
  // Ctrl+D opens a brain dump, Ctrl+F starts focus,
  // Ctrl+R opens routines, Ctrl+E energy and mood.
  bool handleCustomInput() override;
#if FREEINK_CAP_TOUCH
  bool canSwipeDelete(int index) const override { return taskAt(index) >= 0; }
  void swipeDelete(int index) override;
#endif
  void drawFooter() override;
  void drawPanelIcon(const freeink::Icon& icon, int x, int y) const;

  static constexpr freeink::ui::ActionId ACTION_WRITING = ACTION_USER;
  static constexpr freeink::ui::ActionId ACTION_BACKUP = ACTION_USER + 1;
  static constexpr freeink::ui::ActionId ACTION_DUMP = ACTION_USER + 2;
  static constexpr freeink::ui::ActionId ACTION_FOCUS = ACTION_USER + 3;
  static constexpr freeink::ui::ActionId ACTION_ROUTINES = ACTION_USER + 4;
  static constexpr freeink::ui::ActionId ACTION_MOOD = ACTION_USER + 5;
  static void writingTrampoline(const freeink::ui::ActionEvent& event, void* user);
  static void backupTrampoline(const freeink::ui::ActionEvent& event, void* user);
  static void dumpTrampoline(const freeink::ui::ActionEvent& event, void* user);
  static void focusTrampoline(const freeink::ui::ActionEvent& event, void* user);
  static void routinesTrampoline(const freeink::ui::ActionEvent& event, void* user);
  static void moodTrampoline(const freeink::ui::ActionEvent& event, void* user);

  // Task index shown in a row, or -1 for the "+ Add task" row.
  int taskAt(int row) const { return row >= 0 && row < static_cast<int>(rowTask.size()) ? rowTask[row] : -1; }
  int rowOf(int task) const;
  void openWriting();
  void openBackup();
  // Opens the brain dump inbox, or with quickCapture the typing screen straight away.
  void openDump(bool quickCapture);
  // Opens the focus prompt for the selected open task, if any.
  void openFocus();
  void openRoutines();
  void openMood();
  void loadRoutineProgress();
  void reloadTasks();
  void openEditor(int index, std::string initial = {});
  void openTaskMenu(int task);
  // Puts a task in Top 3 slot 1..3 (the slot's old task moves to Later), or 0 to unpin.
  void setTop(int task, uint8_t slot);
  void deleteTask(int task);
  void persistAndRefresh();
  void rebuildRows();

  std::vector<MossTask> tasks;
  MossFocusLog::Stats focusStats;
  int routineSteps = 0;  // all routine steps, and how many are checked today
  int routineDone = 0;
  // Rows point into `tasks` and `rowLabels`; rebuilt whenever `tasks` changes.
  std::vector<freeink::ui::ListItem> rowItems;
  std::vector<int> rowTask;
  std::vector<std::string> rowLabels;
  OptionPopup taskMenu;
  freeink::ui::Rect panel{};  // right column, set while building the screen
  int topCount = 0;
  int topDone = 0;
  int laterOpen = 0;
  char headerText[40] = "Today";
};
