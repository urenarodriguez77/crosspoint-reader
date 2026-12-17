#include "MossWriterActivity.h"

#include <Arduino.h>
#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <Logging.h>

#include <cstdio>

#include "MappedInputManager.h"
#include "MossPages.h"
#include "activities/RenderLock.h"
#include "fontIds.h"

namespace {
constexpr int TEXT_FONT = NOTOSANS_16_FONT_ID;
constexpr int MARGIN_X = 36;
constexpr int MARGIN_TOP = 40;
constexpr unsigned long AUTOSAVE_MS = 15000;
// Fast refreshes leave ghosting on e-ink; a half refresh every so often cleans it.
constexpr int CLEAN_EVERY = 40;
// Only this much text before the cursor is laid out: more than a screenful.
constexpr size_t TAIL_BYTES = 4000;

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

void MossWriterActivity::layoutTail(const int maxWidth, std::vector<Line>& lines) const {
  lines.clear();
  // Start the layout at a paragraph (or at least a word) boundary.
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
  std::string probe;
  const auto widthOf = [&](const size_t from, const size_t to) {
    probe.assign(text, from, to - from);
    return renderer.getTextWidth(TEXT_FONT, probe.c_str());
  };
  while (true) {
    const size_t nl = text.find('\n', pos);
    const size_t paraEnd = nl == std::string::npos ? text.size() : nl;
    // Greedy wrap of [pos, paraEnd) at spaces.
    size_t lineStart = pos;
    size_t lastFit = pos;  // end of the last word that fit on this line
    size_t i = pos;
    while (true) {
      size_t wordEnd = i;
      while (wordEnd < paraEnd && text[wordEnd] != ' ') ++wordEnd;
      if (widthOf(lineStart, wordEnd) <= maxWidth) {
        if (wordEnd >= paraEnd) {
          lines.push_back({lineStart, paraEnd - lineStart});
          break;
        }
        lastFit = wordEnd;
        i = wordEnd + 1;
      } else if (lastFit > lineStart) {
        lines.push_back({lineStart, lastFit - lineStart});
        lineStart = lastFit + 1;  // the space at the break is not drawn
        lastFit = i = lineStart;
      } else {
        // One word wider than the page: break it by characters.
        size_t cut = lineStart + 1;
        while (cut < wordEnd && widthOf(lineStart, cut + 1) <= maxWidth) ++cut;
        lines.push_back({lineStart, cut - lineStart});
        lineStart = lastFit = i = cut;
      }
    }
    if (nl == std::string::npos) break;
    pos = nl + 1;
  }
}

void MossWriterActivity::render(RenderLock&&) {
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  const int lineH = renderer.getLineHeight(TEXT_FONT);
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
  const int textWidth = width - 2 * MARGIN_X;
  const int footerY = height - smallH - 16;

  renderer.clearScreen();

  std::vector<Line> lines;
  layoutTail(textWidth, lines);

  // Typewriter scrolling: the line being typed sits about 60% down the page
  // until the text is shorter than that.
  const int focusY = MARGIN_TOP + ((footerY - MARGIN_TOP - lineH) * 3) / 5;
  const int total = static_cast<int>(lines.size());
  const int above = (focusY - MARGIN_TOP) / lineH;
  const int first = total - 1 > above ? total - 1 - above : 0;
  int y = MARGIN_TOP + (total - 1 > above ? (focusY - MARGIN_TOP) - above * lineH : 0);
  std::string buf;
  int cursorX = MARGIN_X;
  int cursorY = y;
  for (int i = first; i < total; ++i) {
    buf.assign(text, lines[i].start, lines[i].len);
    if (!buf.empty()) renderer.drawText(TEXT_FONT, MARGIN_X, y, buf.c_str());
    if (i == total - 1) {
      cursorX = MARGIN_X + (buf.empty() ? 0 : renderer.getTextWidth(TEXT_FONT, buf.c_str())) + 2;
      cursorY = y;
    }
    y += lineH;
  }
  // Cursor: a thick bar after the last character.
  renderer.fillRect(cursorX, cursorY + 2, 3, lineH - 4);

  if (text.empty()) {
    const bool linked = bleturner::status().connected;
    renderer.drawCenteredText(
        SMALL_FONT_ID, focusY + lineH * 2,
        linked ? "Start typing. Esc or Back saves and leaves." : "Waiting for your Bluetooth keyboard...");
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
