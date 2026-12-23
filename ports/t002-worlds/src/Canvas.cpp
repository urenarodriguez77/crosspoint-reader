#include "Canvas.h"

#include <builtinFonts/ubuntu_10_bold.h>
#include <builtinFonts/ubuntu_10_regular.h>
#include <builtinFonts/ubuntu_12_regular.h>
#include <builtinFonts/ubuntu_8_regular.h>

#include <algorithm>
#include <cstring>

namespace {

// Reads one UTF-8 character. A broken byte becomes the replacement character.
uint32_t codepoint(const std::string_view s, size_t& at) {
  const auto lead = static_cast<uint8_t>(s[at++]);
  if (lead < 0x80) return lead;
  const int more = lead >= 0xF0 ? 3 : lead >= 0xE0 ? 2 : lead >= 0xC0 ? 1 : 0;
  if (more == 0 || at + more > s.size()) return 0xFFFD;
  uint32_t cp = lead & (0x3F >> more);
  for (int i = 0; i < more; ++i) {
    const auto next = static_cast<uint8_t>(s[at]);
    if ((next & 0xC0) != 0x80) return 0xFFFD;
    cp = cp << 6 | (next & 0x3F);
    ++at;
  }
  return cp;
}

}  // namespace

Face::Face(const EpdFontData& data) : font(&data) {
  for (uint32_t c = 0; c < 128; ++c) {
    EpdGlyph scratch;
    const EpdGlyph* glyph = c >= ' ' && c < 127 ? font.getGlyph(c, scratch) : nullptr;
    ascii[c] = glyph ? glyph->advanceX : 0;
  }
  ascii['\t'] = 2 * ascii[' '];
}

int Face::advance(const std::string_view s, size_t& at) const {
  const auto lead = static_cast<uint8_t>(s[at]);
  if (lead < 128) {
    ++at;
    return ascii[lead];
  }
  EpdGlyph scratch;
  const EpdGlyph* glyph = font.getGlyph(codepoint(s, at), scratch);
  return glyph ? glyph->advanceX : 0;
}

int Face::width(const std::string_view s) const {
  int total = 0;
  for (size_t at = 0; at < s.size();) total += advance(s, at);
  return (total + 15) / 16;
}

void Canvas::clear() { memset(bits, 0xFF, sizeof(bits)); }

void Canvas::fill(int x, int y, int w, int h, const bool black) {
  const int right = std::min(x + w, W);
  const int bottom = std::min(y + h, H);
  x = std::max(x, 0);
  y = std::max(y, 0);
  for (int row = y; row < bottom; ++row) {
    for (int col = x; col < right; ++col) {
      uint8_t& cell = bits[row * ROW_BYTES + col / 8];
      const auto bit = static_cast<uint8_t>(0x80 >> (col % 8));
      cell = static_cast<uint8_t>(black ? cell & ~bit : cell | bit);
    }
  }
}

void Canvas::frame(const int x, const int y, const int w, const int h, const int thick) {
  fill(x, y, w, thick, true);
  fill(x, y + h - thick, w, thick, true);
  fill(x, y, thick, h, true);
  fill(x + w - thick, y, thick, h, true);
}

void Canvas::invert(const int x, const int y, const int w, const int h) {
  for (int row = std::max(y, 0); row < std::min(y + h, H); ++row) {
    for (int col = std::max(x, 0); col < std::min(x + w, W); ++col) {
      bits[row * ROW_BYTES + col / 8] ^= static_cast<uint8_t>(0x80 >> (col % 8));
    }
  }
}

int Canvas::text(const Face& face, const int x, const int y, const std::string_view s, const bool black) {
  const EpdFontData& data = *face.font.data;
  int pen = x * 16;
  for (size_t at = 0; at < s.size();) {
    const auto lead = static_cast<uint8_t>(s[at]);
    if (lead < ' ') {
      pen += face.advance(s, at);
      continue;
    }
    EpdGlyph scratch;
    const EpdGlyph* glyph = face.font.getGlyph(codepoint(s, at), scratch);
    if (!glyph) continue;
    const uint8_t* bitmap = data.bitmap + glyph->dataOffset;
    const int left = (pen + 8) / 16 + glyph->left;
    const int top = y + data.ascender - glyph->top;
    int pixel = 0;
    for (int row = 0; row < glyph->height; ++row) {
      for (int col = 0; col < glyph->width; ++col, ++pixel) {
        if (bitmap[pixel >> 3] >> (7 - (pixel & 7)) & 1) fill(left + col, top + row, 1, 1, black);
      }
    }
    pen += glyph->advanceX;
  }
  return (pen + 15) / 16;
}

void Canvas::textIn(const Face& face, const int x, const int y, const int maxW, const std::string_view s,
                    const bool black) {
  if (face.width(s) <= maxW) {
    text(face, x, y, s, black);
    return;
  }
  const int room = (maxW - face.width("...")) * 16;
  int used = 0;
  size_t end = 0;
  for (size_t at = 0; at < s.size();) {
    used += face.advance(s, at);
    if (used > room) break;
    end = at;
  }
  text(face, text(face, x, y, s.substr(0, end), black), y, "...", black);
}

const Face& smallFace() {
  static const Face face(ubuntu_8_regular);
  return face;
}
const Face& uiFace() {
  static const Face face(ubuntu_10_regular);
  return face;
}
const Face& boldFace() {
  static const Face face(ubuntu_10_bold);
  return face;
}
const Face& pageFace() {
  static const Face face(ubuntu_12_regular);
  return face;
}
