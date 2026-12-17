#pragma once

#include <string>
#include <vector>

#include "MossText.h"
#include "activities/Activity.h"

// Moss writer: a distraction-free page for a Bluetooth keyboard. The cursor's
// line stays on a black rule in the middle of the screen. The current sentence
// is black and the others are gray. Arrow keys move the cursor; typing goes in
// at the cursor. Basic Markdown is shown with bold, italic and headings.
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
  // First byte to lay out: a paragraph start some way before the cursor.
  size_t windowStart() const;
  // Wraps [from, ...) into `lines`, stopping after the line that passes `to`.
  void layoutRange(size_t from, size_t to, int maxWidth, std::vector<Line>& lines) const;
  // Calls visit(from, to, x, width, font, style, word) for each word of a line.
  template <typename F>
  void eachWord(const Line& line, int x, F&& visit) const;
  int xInLine(const Line& line, int x0, size_t pos) const;
  size_t posAtX(const Line& line, int x0, int target) const;
  int columnWidth() const;
  int cursorLine(const std::vector<Line>& lines) const;
  void moveVertical(int dir);
  // Draws a line; words outside `sentence` are drawn gray.
  void drawLine(const Line& line, int x, int y, MossText::Range sentence) const;
  void fade(int x, int y, int w, int h) const;
  void saveNow();
  void leave();

  std::string path;
  std::string text;
  size_t cursor = 0;  // byte offset where typing goes
  int goalX = -1;     // column kept while moving up and down; -1 when unset
  bool loadFailed = false;
  bool dirty = false;
  unsigned long lastEditMs = 0;
  int rendersSinceClean = 0;
  int wordCount = 0;
};
