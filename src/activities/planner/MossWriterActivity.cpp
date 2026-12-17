#include "MossWriterActivity.h"

#include <Arduino.h>
#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>

#include "MappedInputManager.h"
#include "MossMarkdown.h"
#include "MossPages.h"
#include "activities/RenderLock.h"
#include "fontIds.h"

namespace {
constexpr int TEXT_FONT = NOTOSANS_16_FONT_ID;
constexpr int HEADING_FONT = NOTOSANS_18_FONT_ID;
constexpr int MARGIN_X = 40;
constexpr int TOP_MARGIN = 12;
// About 70 characters: comfortable line length on the wide screen.
constexpr int MAX_COLUMN = 620;
constexpr int PARA_GAP = 8;
// This many lines above the typing line fade a little; older ones fade more.
constexpr int NEAR_LINES = 3;
constexpr unsigned long AUTOSAVE_MS = 15000;
// Fast refreshes leave ghosting on e-ink; a half refresh every so often cleans it.
constexpr int CLEAN_EVERY = 40;
// Only this much text before the cursor is laid out: more than the upper half holds.
constexpr size_t TAIL_BYTES = 2000;

int countWords(const std::string& s) {
  int words = 0;
  bool inWord = false;
  for (const char c : s) {
    const bool space = c == ' ' || c == '\n' || c == '\t' || c == '\r';
    if (!space && !inWord) ++words;
    inWord = !space;
  }
  return words;
}
}  // namespace

MossWriterActivity::MossWriterActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string path)
    : Activity("MossWriter", renderer, mappedInput), path(std::move(path)) {}

void MossWriterActivity::onEnter() {
  Activity::onEnter();
  loadFailed = !MossPages::load(path, text);
  wordCount = countWords(text);
  rendersSinceClean = CLEAN_EVERY;  // first paint is a clean one
  requestUpdate();
}

void MossWriterActivity::onExit() {
  saveNow();
  Activity::onExit();
}

void MossWriterActivity::saveNow() {
  if (!dirty || loadFailed) return;
  if (MossPages::save(path, text)) dirty = false;
}

void MossWriterActivity::leave() {
  saveNow();
  finish();
}

void MossWriterActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    leave();
    return;
  }

  bleturner::TypedKey key;
  bool changed = false;
  while (bleturner::popTypedKey(key)) {
    using S = bleturner::TypedSpecial;
    if (key.special == S::Escape) {
      leave();
      return;
    }
    if (loadFailed) continue;  // never overwrite a page we could not read
    RenderLock lock(*this);
    if (key.ch != 0) {
      if (text.size() < MossPages::MAX_BYTES - 1) {
        text.push_back(key.ch);
        changed = true;
      }
    } else if (key.special == S::Enter) {
      if (text.size() < MossPages::MAX_BYTES - 1) {
        text.push_back('\n');
        changed = true;
        dirty = true;
        lock.unlock();
        saveNow();  // a paragraph is a natural save point
        continue;
      }
    } else if (key.special == S::Tab) {
      text.append("    ");
      changed = true;
    } else if (key.special == S::Backspace && !text.empty()) {
      size_t cut = text.size() - 1;
      while (cut > 0 && (static_cast<uint8_t>(text[cut]) & 0xC0) == 0x80) --cut;
      text.erase(cut);
      changed = true;
    }
  }
  if (changed) {
    dirty = true;
    lastEditMs = millis();
    wordCount = countWords(text);
    requestUpdate();
  }
  if (dirty && millis() - lastEditMs >= AUTOSAVE_MS) saveNow();
}

namespace {
int fontFor(const uint8_t block) {
  return static_cast<MossMarkdown::Block>(block) == MossMarkdown::Block::Heading1 ? HEADING_FONT : TEXT_FONT;
}

EpdFontFamily::Style styleFor(const uint8_t block, const uint8_t inlineStyle) {
  using MossMarkdown::Block;
  const auto b = static_cast<Block>(block);
  uint8_t style = inlineStyle;
  if (b == Block::Heading1 || b == Block::Heading2) style |= MossMarkdown::BOLD;
  if (b == Block::Quote) style |= MossMarkdown::ITALIC;
  return static_cast<EpdFontFamily::Style>(style);
}

size_t nextCodepoint(const std::string& s, size_t i) {
  ++i;
  while (i < s.size() && (static_cast<uint8_t>(s[i]) & 0xC0) == 0x80) ++i;
  return i;
}
}  // namespace

void MossWriterActivity::layoutTail(const int maxWidth, std::vector<Line>& lines) const {
  lines.clear();
  // Start the layout at a paragraph boundary, so Markdown state starts clean.
  size_t pos = 0;
  if (text.size() > TAIL_BYTES) {
    pos = text.size() - TAIL_BYTES;
    const size_t para = text.find('\n', pos);
    if (para != std::string::npos) {
      pos = para + 1;
    } else {
      const size_t space = text.find(' ', pos);
      pos = space == std::string::npos ? pos : space + 1;
    }
  }

  std::string word;
  while (true) {
    const size_t nl = text.find('\n', pos);
    const size_t paraEnd = nl == std::string::npos ? text.size() : nl;
    const auto kind = MossMarkdown::blockOf(std::string_view(text).substr(pos, paraEnd - pos));
    const auto block = static_cast<uint8_t>(kind);
    const int font = fontFor(block);
    uint8_t state = 0;

    Line line{pos, 0, 0, block, 0, true};
    int lineW = 0;
    int hang = 0;  // set once the block marker has been measured
    size_t i = pos;
    while (i <= paraEnd) {
      size_t wordEnd = i;
      while (wordEnd < paraEnd && text[wordEnd] != ' ') ++wordEnd;
      word.assign(text, i, wordEnd - i);
      const uint8_t stateBefore = state;
      const auto style = styleFor(block, MossMarkdown::wordStyle(word, state));
      const int spaceW = renderer.getSpaceWidth(font, style);
      const int w = word.empty() ? 0 : renderer.getTextWidth(font, word.c_str(), style);
      const bool lineEmpty = i == line.start;
      const int needed = lineEmpty ? w : lineW + spaceW + w;

      if (needed <= maxWidth - line.indent || (lineEmpty && word.empty())) {
        lineW = needed;
      } else if (!lineEmpty) {
        // Wrap before this word; the space at the break is not drawn.
        line.len = i - 1 - line.start;
        lines.push_back(line);
        line = Line{i, 0, static_cast<int16_t>(hang), block, stateBefore, false};
        state = stateBefore;
        continue;  // measure the word again on the new line
      } else {
        // One word wider than the page: break it between characters.
        size_t cut = nextCodepoint(text, i);
        std::string part;
        while (cut < wordEnd) {
          const size_t next = nextCodepoint(text, cut);
          part.assign(text, i, next - i);
          if (renderer.getTextWidth(font, part.c_str(), style) > maxWidth - line.indent) break;
          cut = next;
        }
        line.len = cut - line.start;
        lines.push_back(line);
        uint8_t afterPart = stateBefore;
        MossMarkdown::wordStyle(std::string_view(text).substr(i, cut - i), afterPart);
        line = Line{cut, 0, static_cast<int16_t>(hang), block, afterPart, false};
        state = afterPart;
        lineW = 0;
        i = cut;
        continue;
      }
      if (i == pos && (kind == MossMarkdown::Block::List || kind == MossMarkdown::Block::Quote)) {
        // Wrapped lines of a list item or quote line up after the marker.
        hang = w + spaceW;
      }
      if (wordEnd >= paraEnd) break;
      i = wordEnd + 1;
    }
    line.len = paraEnd - line.start;
    lines.push_back(line);
    if (nl == std::string::npos) break;
    pos = nl + 1;
  }
}

int MossWriterActivity::drawLine(const Line& line, int x, const int y) const {
  const int font = fontFor(line.block);
  uint8_t state = line.inlineState;
  std::string word;
  const size_t end = line.start + line.len;
  size_t i = line.start;
  while (i <= end) {
    size_t wordEnd = i;
    while (wordEnd < end && text[wordEnd] != ' ') ++wordEnd;
    word.assign(text, i, wordEnd - i);
    const auto style = styleFor(line.block, MossMarkdown::wordStyle(word, state));
    if (!word.empty()) {
      renderer.drawText(font, x, y, word.c_str(), true, style);
      x += renderer.getTextWidth(font, word.c_str(), style);
    }
    if (wordEnd >= end) break;
    x += renderer.getSpaceWidth(font, style);
    i = wordEnd + 1;
  }
  return x;
}

void MossWriterActivity::fade(const int x, const int y, const int w, const int h, const int level) const {
  // Whitening part of the ink in a fixed pattern reads as gray on e-ink and
  // keeps the fast black-and-white refresh.
  for (int py = y; py < y + h; ++py) {
    for (int px = x; px < x + w; ++px) {
      const bool keep = level == 1 ? ((px + py) & 1) == 0 : ((px & 1) == 0 && (py & 1) == 0);
      if (!keep) renderer.drawPixel(px, py, false);
    }
  }
}

void MossWriterActivity::render(RenderLock&&) {
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
  const int textWidth = std::min(width - 2 * MARGIN_X, MAX_COLUMN);
  const int left = (width - textWidth) / 2;
  const int footerY = height - smallH - 10;

  renderer.clearScreen();

  std::vector<Line> lines;
  layoutTail(textWidth, lines);

  // The line being typed sits on a black rule in the middle of the screen.
  // Older lines stack upward and fade: the nearest a little, the rest more.
  const int last = static_cast<int>(lines.size()) - 1;
  const int focusH = renderer.getLineHeight(fontFor(lines[last].block));
  const int focusY = (footerY - focusH) / 2;
  const int cursorX = drawLine(lines[last], left + lines[last].indent, focusY);
  renderer.fillRect(cursorX + 2, focusY + 2, 3, focusH - 4);
  renderer.fillRect(left, focusY + focusH + 4, textWidth, 2);

  int y = focusY;
  for (int i = last - 1, above = 1; i >= 0; --i, ++above) {
    const int lineH = renderer.getLineHeight(fontFor(lines[i].block));
    y -= lineH + (lines[i + 1].paraStart ? PARA_GAP : 0);
    if (y < TOP_MARGIN) break;
    const int x = left + lines[i].indent;
    const int endX = drawLine(lines[i], x, y);
    fade(x, y, endX - x, lineH, above <= NEAR_LINES ? 1 : 2);
  }

  if (text.empty()) {
    const bool linked = bleturner::status().connected;
    renderer.drawCenteredText(SMALL_FONT_ID, focusY + focusH * 2,
                              linked ? "Start typing. # heading, **bold**, *italic*, - list. Esc saves and leaves."
                                     : "Waiting for your Bluetooth keyboard...");
  }

  char footer[64];
  if (loadFailed) {
    snprintf(footer, sizeof(footer), "Could not open this page");
  } else {
    snprintf(footer, sizeof(footer), "%d words%s", wordCount, dirty ? "" : "  -  saved");
  }
  renderer.drawCenteredText(SMALL_FONT_ID, footerY, footer, true);

  const bool clean = ++rendersSinceClean >= CLEAN_EVERY;
  if (clean) rendersSinceClean = 0;
  renderer.displayBuffer(clean ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
}
