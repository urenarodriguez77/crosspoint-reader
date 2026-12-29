#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Icon.h"
#include "MossFocusLog.h"
#include "MossTaskStore.h"
#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"
#include "components/themes/moss/MossSlab.h"

// Moss Today: the task list with a Top 3 pinned at the top, held in landscape.
// Tap (or Select) a task to check it off, long-press it for Top 3 / Edit /
// Delete, swipe it sideways to delete it. The right column has Writing and a
// summary. Tasks live in /moss/tasks.txt.
// Touch boards get the Slab look: the first open task fills the left half and
// the list holds the others.
class MossPlannerActivity final : public UiListActivity {
 public:
  MossPlannerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void render(RenderLock&& lock) override;

 private:
  int listCount() const override { return static_cast<int>(rowItems.size()); }
  int selectableCount() const override { return static_cast<int>(rowTask.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
  void onRowAction(const freeink::ui::ActionEvent& event) override;
  void drawChrome() override;
  const char* headerTitle() const override { return headerText; }
  void onBackButton() override;
  bool takesBluetoothTyping() const override { return true; }
  // Bluetooth keyboard: arrows move, Enter checks off, typing starts a new task, Tab opens writing,
  // Ctrl+D opens a brain dump, Ctrl+F starts focus,
  // Ctrl+R opens routines, Ctrl+E energy and mood, Ctrl+W wins, Ctrl+B worlds.
  bool handleCustomInput() override;
#if FREEINK_CAP_TOUCH
  bool canSwipeDelete(int listRow) const override { return taskAt(rowOfListRow(listRow)) >= 0; }
  void swipeDelete(int listRow) override;
#endif
  void drawFooter() override;

  // One action for every side-panel button; the button's value says which.
  // The UI host holds only six handlers, two of them the list's own.
  static constexpr freeink::ui::ActionId ACTION_PANEL = ACTION_USER;
  enum PanelButton : int16_t {
    PANEL_WRITING,
    PANEL_DUMP,
    PANEL_FOCUS,
    PANEL_ROUTINES,
    PANEL_MOOD,
    PANEL_SYNC,
    PANEL_WINS,
    PANEL_WORLDS,
    PANEL_SLAB,         // long press on the current task
    PANEL_SLAB_BUTTON,  // "Done", or "Add task" when nothing is open
  };
  static constexpr int PANEL_BUTTONS = 8;
  struct PanelIcon {
    const freeink::Icon& icon;
    PanelButton which;
    const char* key;  // with Ctrl; shown where there is no touch
  };
  static const PanelIcon PANEL_ICONS[PANEL_BUTTONS];
  static void panelTrampoline(const freeink::ui::ActionEvent& event, void* user);

  // Rows count the slab first; list hooks (events, swipe delete) count list rows only.
  int rowOfListRow(int listRow) const { return listRow + slabRows; }
  // Task index shown in a row, or -1 for the "+ Add task" row.
  int taskAt(int row) const { return row >= 0 && row < static_cast<int>(rowTask.size()) ? rowTask[row] : -1; }
  int rowOf(int task) const;
  int16_t keyHeight() const;
  int16_t buttonHeight() const;
  // Checks a task on or off, keeps the win log in step, and selects `selectAfter` (-1: the task).
  void toggleTask(int task, int selectAfter);
#if FREEINK_CAP_TOUCH
  void buildSlab(UiScreen& screen);
  void drawSlab();
#endif
  void openWriting();
  void openBackup();
  // Opens the brain dump inbox, or with quickCapture the typing screen straight away.
  void openDump(bool quickCapture);
  // Opens the focus prompt for the selected open task, if any.
  void openFocus();
  void openRoutines();
  void openMood();
  void openWins();
  void openWorlds();
  void loadRoutineProgress();
  void reloadTasks();
  void openEditor(int index, std::string initial = {});
  void openTaskMenu(int task);
  // Puts a task in Top 3 slot 1..3 (the slot's old task moves to Later), or 0 to unpin.
  void setTop(int task, uint8_t slot);
  void deleteTask(int task);
  // Runs `change` on the tasks, rebuilds the rows, selects the row `select` gives, and saves.
  void changeTasks(const std::function<void()>& change, const std::function<int()>& select = nullptr);
  // Redraws after another screen closed.
  void refreshAfterScreen();
  void rebuildRows();

  std::vector<MossTask> tasks;
  MossFocusLog::Stats focusStats;
  int routineSteps = 0;  // all routine steps, and how many are checked today
  int routineDone = 0;
  // Every selectable row. The first `slabRows` of them (0 or 1) are drawn in the
  // slab, the rest are the list's rowItems.
  std::vector<int> rowTask;
  int slabRows = 0;
  bool slabLook = false;
  uint8_t slabRenders = 0;
  int revealWidth = 0;  // swipe-to-delete button of row revealRow
  int revealRow = -1;
  // Rows point into `tasks` and `rowLabels`; rebuilt whenever `tasks` changes.
  std::vector<freeink::ui::ListItem> rowItems;
  std::vector<std::string> rowLabels;
  OptionPopup taskMenu;
  freeink::ui::Rect panel{};  // right column, set while building the screen
  int topCount = 0;
  int topDone = 0;
  int laterOpen = 0;
  char headerText[40] = "Today";
};
