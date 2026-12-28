#pragma once

#include <string>
#include <vector>

#include "activities/Activity.h"

// Brain dump capture for a Bluetooth keyboard: type a thought, Enter saves it
// to the inbox and clears the line for the next one. Earlier thoughts sit
// above in gray. Esc or Back leaves; nothing typed is lost on the way out.
class MossDumpActivity final : public Activity {
 public:
  MossDumpActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string initial = {});

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return true; }
  bool takesBluetoothTyping() const override { return true; }

 private:
  void commit();

  std::string line;
  std::vector<std::string> recent;  // inbox tail, newest last
  int added = 0;
  bool saveFailed = false;
  int rendersSinceClean = 0;
};
