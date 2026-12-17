#pragma once

#include <string>
#include <vector>

#include "activities/Activity.h"

// Moss writer: a distraction-free page for a Bluetooth keyboard. The line being
// typed stays on a black rule in the middle of the screen; older lines move up
// and fade to gray. Basic Markdown is shown with bold, italic and headings.
// Saves on Enter, after a pause, and on exit.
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
    int16_t indent;       // hanging indent of wrapped list and quote lines
    uint8_t block;        // MossMarkdown::Block
    uint8_t inlineState;  // bold/italic state at the start of the line
    bool paraStart;
  };
  // Wraps the text before the cursor into `lines` (only the tail that can show).
  void layoutTail(int maxWidth, std::vector<Line>& lines) const;
  // Draws one laid-out line; returns the x after its last character.
  int drawLine(const Line& line, int x, int y) const;
  // Lightens what is already drawn in a rect: 1 = half the ink, 2 = three quarters.
  void fade(int x, int y, int w, int h, int level) const;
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
