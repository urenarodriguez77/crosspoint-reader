#include "MossDumpActivity.h"

#include <BlePageTurner.h>
#include <GfxRenderer.h>

#include <algorithm>
#include <cstdio>

#include "MappedInputManager.h"
#include "MossInbox.h"
#include "activities/RenderLock.h"
#include "fontIds.h"

namespace {
constexpr int TEXT_FONT = NOTOSANS_16_FONT_ID;
constexpr int MARGIN_X = 40;
constexpr int MAX_COLUMN = 620;
constexpr int CLEAN_EVERY = 40;
constexpr size_t RECENT = 8;
constexpr uint8_t CTRL_MASK = 0x11;  // left or right Ctrl in HID modifier bits

// Same gray as the writer: half the ink whitened in a checker pattern.
void fade(const GfxRenderer& renderer, const int x, const int y, const int w, const int h) {
  for (int py = y; py < y + h; ++py) {
    for (int px = x + ((x + py) & 1); px < x + w; px += 2) renderer.drawPixel(px, py, false);
  }
}
}  // namespace

MossDumpActivity::MossDumpActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string initial)
    : Activity("MossDump", renderer, mappedInput), line(std::move(initial)) {}

void MossDumpActivity::onEnter() {
  Activity::onEnter();
  MossInbox::load(recent);
  if (recent.size() > RECENT) recent.erase(recent.begin(), recent.end() - RECENT);
  rendersSinceClean = CLEAN_EVERY;
  requestUpdate();
}

void MossDumpActivity::onExit() {
  commit();  // a half-typed thought is kept, not dropped
  Activity::onExit();
}

void MossDumpActivity::commit() {
  if (line.empty()) return;
  if (!MossInbox::append(line)) {
    saveFailed = true;
    return;
  }
  saveFailed = false;
  recent.push_back(line);
  if (recent.size() > RECENT) recent.erase(recent.begin());
  line.clear();
  ++added;
}

void MossDumpActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  bleturner::TypedKey key;
  bool changed = false;
  while (bleturner::popTypedKey(key)) {
    using S = bleturner::TypedSpecial;
    if (key.special == S::Escape) {
      finish();
      return;
    }
    if (key.mods & CTRL_MASK) continue;  // shortcuts are not text
    RenderLock lock(*this);
    if (key.ch != 0) {
      if (line.size() < MossInbox::MAX_TEXT) line.push_back(key.ch);
    } else if (key.special == S::Enter) {
      commit();
    } else if (key.special == S::Backspace && !line.empty()) {
      size_t cut = line.size() - 1;
      while (cut > 0 && (static_cast<uint8_t>(line[cut]) & 0xC0) == 0x80) --cut;
      line.erase(cut);
    }
    changed = true;
  }
  if (changed) requestUpdate();
}

void MossDumpActivity::render(RenderLock&&) {
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  const int lineH = renderer.getLineHeight(TEXT_FONT);
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
  const int column = std::min(width - 2 * MARGIN_X, MAX_COLUMN);
  const int left = (width - column) / 2;
  const int footerY = height - smallH - 10;

  renderer.clearScreen();
  renderer.drawText(SMALL_FONT_ID, left, 12, "Brain dump", true, EpdFontFamily::BOLD);

  // The line being typed sits on the rule in the middle; only its tail shows.
  const int focusY = (footerY - lineH) / 2;
  size_t from = 0;
  while (from < line.size() && renderer.getTextWidth(TEXT_FONT, line.c_str() + from) > column - 8) {
    ++from;
    while (from < line.size() && (static_cast<uint8_t>(line[from]) & 0xC0) == 0x80) ++from;
  }
  const char* shown = line.c_str() + from;
  if (*shown) renderer.drawText(TEXT_FONT, left, focusY, shown);
  const int cursorX = left + (*shown ? renderer.getTextWidth(TEXT_FONT, shown) : 0) + 2;
  renderer.fillRect(cursorX, focusY + 2, 3, lineH - 4);
  renderer.fillRect(left, focusY + lineH + 4, column, 2);

  // Earlier thoughts, newest nearest the rule, in gray.
  int y = focusY;
  for (int i = static_cast<int>(recent.size()) - 1; i >= 0; --i) {
    y -= lineH + 4;
    if (y < 12 + smallH + 8) break;
    const std::string& t = recent[i];
    std::string clipped = t;
    while (!clipped.empty() && renderer.getTextWidth(TEXT_FONT, clipped.c_str()) > column) clipped.pop_back();
    while (!clipped.empty() && (static_cast<uint8_t>(clipped.back()) & 0xC0) == 0x80) clipped.pop_back();
    if (clipped.size() < t.size() && !clipped.empty()) clipped.back() = '.';
    renderer.drawText(TEXT_FONT, left, y, clipped.c_str());
    fade(renderer, left, y, renderer.getTextWidth(TEXT_FONT, clipped.c_str()), lineH);
  }

  if (line.empty() && recent.empty()) {
    const bool linked = bleturner::status().connected;
    renderer.drawCenteredText(SMALL_FONT_ID, focusY + lineH * 2,
                              linked ? "Type whatever is on your mind. Enter for the next thought."
                                     : "Waiting for your Bluetooth keyboard...");
  }

  char footer[96];
  if (saveFailed) {
    snprintf(footer, sizeof(footer), "Could not save. The inbox may be full (%d).",
             static_cast<int>(MossInbox::MAX_ITEMS));
  } else {
    snprintf(footer, sizeof(footer), "%d added  -  Enter: next  -  Esc: done", added);
  }
  renderer.drawCenteredText(SMALL_FONT_ID, footerY, footer);

  const bool clean = ++rendersSinceClean >= CLEAN_EVERY;
  if (clean) rendersSinceClean = 0;
  renderer.displayBuffer(clean ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
}
