#pragma once

#include <string>
#include <vector>

#include "activities/Activity.h"

// Moss writer: a distraction-free page for a Bluetooth keyboard. Only the text,
// in a large font, with the line being typed held near the middle of the
// screen (typewriter scrolling). Saves on Enter, after a pause, and on exit.
class MossWriterActivity final : public Activity {
 public:
  MossWriterActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string path);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return true; }
  bool takesBluetoothTyping() const override { return true; }

 private:
  struct Line {
    size_t start;
    size_t len;
  };
  // Wraps the text before the cursor into `lines` (only the tail that can show).
  void layoutTail(int maxWidth, std::vector<Line>& lines) const;
  void saveNow();
  void leave();

  std::string path;
  std::string text;
  bool loadFailed = false;
  bool dirty = false;
  unsigned long lastEditMs = 0;
  int rendersSinceClean = 0;
  int wordCount = 0;
};
