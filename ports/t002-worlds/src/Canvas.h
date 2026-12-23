#pragma once

#include <EpdFont.h>
#include <World.h>

#include <cstdint>
#include <string>
#include <string_view>

// A 1-bit picture of the whole panel (1 = white), and the few drawing calls the
// app needs. No Arduino code, so the same screens can be drawn on a computer.
class Canvas final : public world::Ink {
 public:
  static constexpr int W = 792;
  static constexpr int H = 272;
  static constexpr int ROW_BYTES = W / 8;

  void clear();
  void fill(int x, int y, int w, int h, bool black) override;
  void frame(int x, int y, int w, int h, int thick = 1);
  void invert(int x, int y, int w, int h);
  // `y` is the top of the line. Returns the x after the last letter.
  int text(const class Face& face, int x, int y, std::string_view s, bool black = true);
  // Cuts text that is too wide and ends it with "...".
  void textIn(const Face& face, int x, int y, int maxW, std::string_view s, bool black = true);

  const uint8_t* data() const { return bits; }
  bool black(int x, int y) const { return (bits[y * ROW_BYTES + x / 8] >> (7 - x % 8) & 1) == 0; }

 private:
  uint8_t bits[ROW_BYTES * H];
};

// A built-in font with its ASCII widths kept in RAM, because word wrap measures
// a whole page after every key.
class Face {
 public:
  explicit Face(const EpdFontData& data);
  int lineHeight() const { return font.data->advanceY; }
  int width(std::string_view s) const;
  // Width of one character in 1/16 pixels; moves `at` to the next one.
  int advance(std::string_view s, size_t& at) const;

 private:
  friend class Canvas;
  EpdFont font;
  uint16_t ascii[128];
};

const Face& smallFace();
const Face& uiFace();
const Face& boldFace();
const Face& pageFace();
