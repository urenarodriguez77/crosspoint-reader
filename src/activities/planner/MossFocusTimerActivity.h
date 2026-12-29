#pragma once

#include <string>

#include "MossFocusLog.h"
#include "activities/Activity.h"
#include "components/themes/moss/MossSlab.h"

// A running focus block: big minutes-left digits that change once a minute,
// the task, and a progress bar. Stopping early asks twice and still counts
// the minutes done. Touch boards get the Slab look. The device stays awake until the block ends.
class MossFocusTimerActivity final : public Activity {
 public:
  MossFocusTimerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string task, int minutes);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return state == State::Running; }
  bool takesBluetoothTyping() const override { return true; }

 private:
  enum class State { Running, Done };

  int focusedMinutes() const;
  int minutesLeft() const;  // rounded up
  // Ends the block, writes it to the log, and shows the XP screen.
  void endBlock(bool finished);
  // First stop press asks; a second one within a few seconds stops.
  void askToStop();
#if FREEINK_CAP_TOUCH
  void renderSlab();
#endif

  std::string task;
  int planned;
  State state = State::Running;
  unsigned long startMs = 0;
  unsigned long stopAskedMs = 0;  // 0 when not asking
  int shownLeft = -1;             // minutes left on screen
  int fastRenders = 0;
  int earned = 0;
  int minutesDone = 0;
  bool finished = false;
  bool saveFailed = false;
  MossFocusLog::Stats stats;
};
