#include "MossWriterActivity.h"

#include <Arduino.h>
#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>

#include "MappedInputManager.h"
#include "MossMarkdown.h"
#include "MossPages.h"
#include "MossPopup.h"
#include "MossText.h"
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
constexpr unsigned long AUTOSAVE_MS = 15000;
// Fast refreshes leave ghosting on e-ink; a half refresh every so often cleans it.
constexpr int CLEAN_EVERY = 40;
// Text laid out on each side of the cursor: more than half a screen holds.
constexpr size_t WINDOW_BYTES = 1500;
// Page Up and Page Down move the cursor this many lines.
constexpr int PAGE_LINES = 6;
// Space under the black rule before the next line.
constexpr int RULE_GAP = 10;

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
  loadFailed = !MossPages::load(path, text, isNew);
  cursor = text.size();
  wordCount = countWords(text);
  rendersSinceClean = CLEAN_EVERY;  // first paint is a clean one
  requestUpdate();
}

void MossWriterActivity::onExit() {
  if (!saveNow()) LOG_ERR("MOSS", "Left with unsaved text: %s", path.c_str());
  unsavedMenu.dismiss();
  Activity::onExit();
}

bool MossWriterActivity::saveNow() {
  if (!dirty || loadFailed) return true;
  // The card may be back after it was taken out; it only works once restarted.
  if (saveFailed) Storage.remount();
  // With no card in, an old page looks like a new one. Never write over it.
  if (isNew && Storage.exists(path.c_str())) path = MossPages::freePath(path);
  saveFailed = path.empty() || !MossPages::save(path, text);
  dirty = saveFailed;
  if (!saveFailed) isNew = false;
  return !dirty;
}

void MossWriterActivity::leave() {
  if (saveNow()) {
    finish();
  } else {
    askUnsaved();
  }
}

bool MossWriterActivity::handleHomeGesture() {
  if (saveNow()) return false;
  askUnsaved();
  return true;
}

void MossWriterActivity::askUnsaved() {
  const char* options[] = {"Try again", "Keep writing", "Lose the changes"};
  unsavedMenu.showMessage("This page could not be saved", "Is the SD card in? Your text is still here.", options, 3, 0,
                          [this](const int choice) {
                            if (choice == 0) leave();
                            if (choice == 2) {
                              dirty = false;
                              saveFailed = false;
                              finish();
                            }
                          });
  requestUpdate();
}

void MossWriterActivity::loop() {
  if (MossPopup::input(unsavedMenu, mappedInput, [this] { requestUpdate(); })) return;
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    leave();
    return;
  }

  bleturner::TypedKey key;
  bool edited = false;
  bool moved = false;
  while (bleturner::popTypedKey(key)) {
    using S = bleturner::TypedSpecial;
    if (key.special == S::Escape) {
      leave();
      return;
    }
    if (loadFailed) continue;  // never overwrite a page we could not read
    RenderLock lock(*this);
    const bool room = text.size() < MossPages::MAX_BYTES - 4;
    if (key.special != S::Up && key.special != S::Down) goalX = -1;
    if (key.ch != 0) {
      if (room) {
        text.insert(cursor, 1, key.ch);
        ++cursor;
        dirty = edited = true;
      }
    } else if (key.special == S::Enter) {
      if (room) {
        text.insert(cursor, 1, '\n');
        ++cursor;
        dirty = true;  // before saving
        lock.unlock();
        if (!saveFailed) saveNow();  // a paragraph is a natural save point
        edited = true;
      }
    } else if (key.special == S::Tab) {
      if (room) {
        text.insert(cursor, "    ");
        cursor += 4;
        dirty = edited = true;
      }
    } else if (key.special == S::Backspace && cursor > 0) {
      const size_t from = MossText::prevChar(text, cursor);
      text.erase(from, cursor - from);
      cursor = from;
      dirty = edited = true;
    } else if (key.special == S::Delete && cursor < text.size()) {
      text.erase(cursor, MossText::nextChar(text, cursor) - cursor);
      dirty = edited = true;
    } else if (key.special == S::Left) {
      cursor = MossText::prevChar(text, cursor);
      moved = true;
    } else if (key.special == S::Right) {
      cursor = MossText::nextChar(text, cursor);
      moved = true;
    } else if (key.special == S::Up || key.special == S::Down) {
      moveVertical(key.special == S::Up ? -1 : 1);
      moved = true;
    } else if (key.special == S::Home) {
      while (cursor > 0 && text[cursor - 1] != '\n') --cursor;
      moved = true;
    } else if (key.special == S::End) {
      while (cursor < text.size() && text[cursor] != '\n') ++cursor;
      moved = true;
    } else if (key.special == S::PageUp || key.special == S::PageDown) {
      for (int i = 0; i < PAGE_LINES; ++i) moveVertical(key.special == S::PageUp ? -1 : 1);
      moved = true;
    }
  }
  // Without a keyboard, a swipe or a page button still scrolls the page.
  using Input = MappedInputManager;
  const auto swipe = mappedInput.wasSwipe();
  const bool back = swipe == Input::SwipeDir::Down || mappedInput.wasPressed(Input::Button::NavPrevious);
  const bool on = swipe == Input::SwipeDir::Up || mappedInput.wasPressed(Input::Button::NavNext);
  if (back || on) {
    RenderLock lock(*this);
    for (int i = 0; i < PAGE_LINES; ++i) moveVertical(back ? -1 : 1);
    moved = true;
  }
  if (edited) {
    lastEditMs = millis();
    wordCount = countWords(text);
  }
  if (edited || moved) requestUpdate();
  if (dirty && millis() - lastEditMs >= AUTOSAVE_MS && !saveNow()) {
    lastEditMs = millis();  // wait before the next try
    requestUpdate();        // the footer says so
  }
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

size_t MossWriterActivity::windowStart() const {
  // Lay out from a paragraph start, so Markdown state starts clean.
  if (cursor <= WINDOW_BYTES) return 0;
  const size_t from = cursor - WINDOW_BYTES;
  const size_t para = text.find('\n', from);
  if (para != std::string::npos && para < cursor) return para + 1;
  const size_t space = text.find(' ', from);
  return space != std::string::npos && space < cursor ? space + 1 : from;
}

void MossWriterActivity::layoutRange(const size_t from, const size_t to, const int maxWidth,
                                     std::vector<Line>& lines) const {
  lines.clear();
  size_t pos = from;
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
        if (i > to) return;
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
        if (cut > to) return;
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
    if (nl == std::string::npos || nl + 1 > to) break;
    pos = nl + 1;
  }
}

template <typename F>
void MossWriterActivity::eachWord(const Line& line, int x, F&& visit) const {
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
    const int w = word.empty() ? 0 : renderer.getTextWidth(font, word.c_str(), style);
    visit(i, wordEnd, x, w, font, style, word);
    x += w;
    if (wordEnd >= end) break;
    x += renderer.getSpaceWidth(font, style);
    i = wordEnd + 1;
  }
}

int MossWriterActivity::xInLine(const Line& line, const int x0, const size_t pos) const {
  int found = x0;
  eachWord(line, x0,
           [&](size_t from, size_t to, int x, int w, int font, EpdFontFamily::Style style, const std::string& word) {
             if (pos < from || pos > to) return;
             if (pos == to) {
               found = x + w;
             } else if (pos == from) {
               found = x;
             } else {
               const std::string part = word.substr(0, pos - from);
               found = x + renderer.getTextWidth(font, part.c_str(), style);
             }
           });
  return found;
}

size_t MossWriterActivity::posAtX(const Line& line, const int x0, const int target) const {
  size_t best = line.start;
  int bestDist = INT_MAX;
  eachWord(line, x0,
           [&](size_t from, size_t to, int x, int, int font, EpdFontFamily::Style style, const std::string& word) {
             for (size_t p = from;; p = MossText::nextChar(text, p)) {
               int px = x;
               if (p > from) {
                 const std::string part = word.substr(0, p - from);
                 px += renderer.getTextWidth(font, part.c_str(), style);
               }
               const int dist = std::abs(px - target);
               if (dist < bestDist) {
                 bestDist = dist;
                 best = p;
               }
               if (p >= to) break;
             }
           });
  return best;
}

int MossWriterActivity::columnWidth() const { return std::min(renderer.getScreenWidth() - 2 * MARGIN_X, MAX_COLUMN); }

int MossWriterActivity::cursorLine(const std::vector<Line>& lines) const {
  int k = 0;
  for (int i = 0; i < static_cast<int>(lines.size()); ++i) {
    if (lines[i].start <= cursor) k = i;
  }
  return k;
}

void MossWriterActivity::moveVertical(const int dir) {
  std::vector<Line> lines;
  layoutRange(windowStart(), cursor + WINDOW_BYTES, columnWidth(), lines);
  const int k = cursorLine(lines);
  if (goalX < 0) goalX = xInLine(lines[k], lines[k].indent, cursor);
  const int target = k + dir;
  if (target < 0) {
    cursor = lines[0].start;
  } else if (target >= static_cast<int>(lines.size())) {
    cursor = lines.back().start + lines.back().len;
  } else {
    cursor = posAtX(lines[target], lines[target].indent, goalX);
  }
}

void MossWriterActivity::fade(const int x, const int y, const int w, const int h) const {
  // Whitening half the ink in a checker pattern reads as gray on e-ink and
  // keeps the fast black-and-white refresh.
  for (int py = y; py < y + h; ++py) {
    for (int px = x + ((x + py) & 1); px < x + w; px += 2) renderer.drawPixel(px, py, false);
  }
}

void MossWriterActivity::drawLine(const Line& line, const int x, const int y, const MossText::Range sentence) const {
  const int lineH = renderer.getLineHeight(fontFor(line.block));
  eachWord(line, x,
           [&](size_t from, size_t to, int wx, int w, int font, EpdFontFamily::Style style, const std::string& word) {
             if (word.empty()) return;
             renderer.drawText(font, wx, y, word.c_str(), true, style);
             const bool current = to > sentence.start && from < sentence.end;
             if (!current) fade(wx, y, w, lineH);
           });
}

void MossWriterActivity::render(RenderLock&&) {
  if (unsavedMenu.processRender(renderer, mappedInput)) return;
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
  const int textWidth = columnWidth();
  const int left = (width - textWidth) / 2;
  const int footerY = height - smallH - 10;

  renderer.clearScreen();

  std::vector<Line> lines;
  layoutRange(windowStart(), cursor + WINDOW_BYTES, textWidth, lines);
  const auto sentence = MossText::sentenceAt(text, cursor);

  // The cursor's line sits on a black rule in the middle of the screen. The
  // current sentence is black; the sentences before and after it are gray.
  const int k = cursorLine(lines);
  const int focusH = renderer.getLineHeight(fontFor(lines[k].block));
  const int focusY = (footerY - focusH) / 2;
  drawLine(lines[k], left + lines[k].indent, focusY, sentence);
  const int cursorX = xInLine(lines[k], left + lines[k].indent, cursor);
  renderer.fillRect(cursorX + 1, focusY + 2, 3, focusH - 4);
  renderer.fillRect(left, focusY + focusH + 4, textWidth, 2);

  int y = focusY;
  for (int i = k - 1; i >= 0; --i) {
    const int lineH = renderer.getLineHeight(fontFor(lines[i].block));
    y -= lineH + (lines[i + 1].paraStart ? PARA_GAP : 0);
    if (y < TOP_MARGIN) break;
    drawLine(lines[i], left + lines[i].indent, y, sentence);
  }
  y = focusY + focusH + RULE_GAP;
  for (int i = k + 1; i < static_cast<int>(lines.size()); ++i) {
    const int lineH = renderer.getLineHeight(fontFor(lines[i].block));
    if (lines[i].paraStart) y += PARA_GAP;
    if (y + lineH > footerY - 4) break;
    drawLine(lines[i], left + lines[i].indent, y, sentence);
    y += lineH;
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
  } else if (dirty && saveFailed) {
    snprintf(footer, sizeof(footer), "%d words  -  NOT SAVED, check the SD card", wordCount);
  } else {
    snprintf(footer, sizeof(footer), "%d words%s", wordCount, dirty ? "" : "  -  saved");
  }
  renderer.drawCenteredText(SMALL_FONT_ID, footerY, footer, true);

  const bool clean = ++rendersSinceClean >= CLEAN_EVERY;
  if (clean) rendersSinceClean = 0;
  renderer.displayBuffer(clean ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
}
