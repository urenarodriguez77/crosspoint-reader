#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "Canvas.h"

// The text of one page with a cursor and word wrap.
class Editor {
 public:
  void open(std::string newText);
  const std::string& text() const { return body; }
  size_t cursor() const { return at; }

  // False when the page is full.
  bool insert(std::string_view s);
  void backspace();
  void erase();
  void left();
  void right();
  void vertical(int lines);
  void home();
  void end();

  // Draws as many lines as fit and keeps the cursor on screen.
  void draw(Canvas& canvas, int x, int y, int w, int h);

 private:
  size_t lineOf(size_t offset) const;
  size_t lineEnd(size_t line) const;
  void wrap();
  void moved();

  std::string body;
  size_t at = 0;
  std::vector<uint32_t> lines;  // where each screen line starts
  int width = 760;
  size_t top = 0;    // first line on screen
  int columnX = -1;  // x kept while moving up and down
};
