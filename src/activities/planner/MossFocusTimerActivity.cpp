#include "MossFocusTimerActivity.h"

#include <Arduino.h>
#include <BlePageTurner.h>
#include <GfxRenderer.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "MappedInputManager.h"
#include "MossWins.h"
#include "activities/RenderLock.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {
constexpr unsigned long MINUTE_MS = 60UL * 1000UL;
constexpr unsigned long STOP_CONFIRM_MS = 5000;
constexpr int DIGIT_H = 150;
constexpr int DIGIT_H_SHORT = 84;  // on a short screen
constexpr int DIGIT_W = 80;
constexpr int SEGMENT = 16;  // stroke thickness of the big digits
constexpr int DIGIT_GAP = 24;

// Seven-segment digit in a DIGIT_W x height box: sharp on e-ink at any size,
// and no large font in flash.
void drawDigit(const GfxRenderer& r, const int x, const int y, const int height, const int digit) {
  // Segments a..g as bits 0..6.
  static constexpr uint8_t MASKS[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
  const uint8_t m = MASKS[digit % 10];
  const int half = height / 2;
  if (m & 0x01) r.fillRect(x, y, DIGIT_W, SEGMENT);                          // a
  if (m & 0x02) r.fillRect(x + DIGIT_W - SEGMENT, y, SEGMENT, half);         // b
  if (m & 0x04) r.fillRect(x + DIGIT_W - SEGMENT, y + half, SEGMENT, half);  // c
  if (m & 0x08) r.fillRect(x, y + height - SEGMENT, DIGIT_W, SEGMENT);       // d
  if (m & 0x10) r.fillRect(x, y + half, SEGMENT, half);                      // e
  if (m & 0x20) r.fillRect(x, y, SEGMENT, half);                             // f
  if (m & 0x40) r.fillRect(x, y + half - SEGMENT / 2, DIGIT_W, SEGMENT);     // g
}

void drawNumber(const GfxRenderer& r, const int centerX, const int y, const int height, const int value) {
  char text[8];
  snprintf(text, sizeof(text), "%d", value);
  const int count = static_cast<int>(strlen(text));
  int x = centerX - (count * DIGIT_W + (count - 1) * DIGIT_GAP) / 2;
  for (int i = 0; i < count; ++i, x += DIGIT_W + DIGIT_GAP) drawDigit(r, x, y, height, text[i] - '0');
}

// Clips `text` to `width` pixels, ending in "..." when cut.
std::string fit(const GfxRenderer& r, const int font, std::string text, const int width) {
  if (r.getTextWidth(font, text.c_str()) <= width) return text;
  while (!text.empty() && r.getTextWidth(font, (text + "...").c_str()) > width) {
    text.pop_back();
    while (!text.empty() && (static_cast<uint8_t>(text.back()) & 0xC0) == 0x80) text.pop_back();
  }
  return text + "...";
}
}  // namespace

MossFocusTimerActivity::MossFocusTimerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string task,
                                               const int minutes)
    : Activity("MossFocusTimer", renderer, mappedInput), task(std::move(task)), planned(minutes) {}

void MossFocusTimerActivity::onEnter() {
  Activity::onEnter();
  startMs = millis();
  stats = MossFocusLog::load();
  requestUpdate();
}

void MossFocusTimerActivity::onExit() {
  if (state == State::Running && focusedMinutes() >= MossFocusLog::MIN_MINUTES) {
    MossFocusLog::append(focusedMinutes(), planned, false, task);  // leaving still counts the minutes done
  }
  Activity::onExit();
}

int MossFocusTimerActivity::focusedMinutes() const {
  return std::min(planned, static_cast<int>((millis() - startMs) / MINUTE_MS));
}

int MossFocusTimerActivity::minutesLeft() const {
  const unsigned long elapsed = millis() - startMs;
  const unsigned long total = static_cast<unsigned long>(planned) * MINUTE_MS;
  return elapsed >= total ? 0 : static_cast<int>((total - elapsed + MINUTE_MS - 1) / MINUTE_MS);
}

void MossFocusTimerActivity::endBlock(const bool done) {
  state = State::Done;
  finished = done;
  minutesDone = done ? planned : focusedMinutes();
  earned = 0;
  if (minutesDone >= MossFocusLog::MIN_MINUTES) {
    saveFailed = !MossFocusLog::append(minutesDone, planned, done, task);
    if (!saveFailed) {
      if (done) {
        char win[160];
        snprintf(win, sizeof(win), "Focused %d min%s%s", minutesDone, task.empty() ? "" : ": ", task.c_str());
        MossWins::add(win);
      }
      earned = MossFocusLog::xpFor(minutesDone, done);
      stats = MossFocusLog::load();
    }
  }
  requestUpdate();
}

void MossFocusTimerActivity::askToStop() {
  if (stopAskedMs != 0 && millis() - stopAskedMs < STOP_CONFIRM_MS) {
    endBlock(false);
    return;
  }
  stopAskedMs = millis();
  if (stopAskedMs == 0) stopAskedMs = 1;
  requestUpdate();
}

void MossFocusTimerActivity::loop() {
  using B = MappedInputManager::Button;
  int tapX = 0;
  int tapY = 0;
  const bool tapped = mappedInput.wasScreenTapped(tapX, tapY);
  const bool back = mappedInput.wasReleased(B::Back) || mappedInput.wasBackGesture();
  const bool confirm = mappedInput.wasReleased(B::Confirm);
  bool escape = false;
  bool enter = false;
  bleturner::TypedKey key;
  while (bleturner::popTypedKey(key)) {
    escape |= key.special == bleturner::TypedSpecial::Escape;
    enter |= key.special == bleturner::TypedSpecial::Enter || key.ch == ' ';
  }

  if (state == State::Done) {
    if (tapped || back || confirm || escape || enter) finish();
    return;
  }
  if (millis() - startMs >= static_cast<unsigned long>(planned) * MINUTE_MS) {
    endBlock(true);
    return;
  }
  if (tapped || back || escape) {
    askToStop();
    return;
  }
  if (stopAskedMs != 0 && millis() - stopAskedMs >= STOP_CONFIRM_MS) {
    stopAskedMs = 0;  // the question times out
    fastRenders = 0;  // its black box needs a clean refresh
    requestUpdate();
  }
  if (minutesLeft() != shownLeft) requestUpdate();
}

#if FREEINK_CAP_TOUCH
void MossFocusTimerActivity::renderSlab() {
  renderer.clearScreen();
  MossSlab::drawBar(renderer, "FOCUS", state == State::Running && stopAskedMs == 0 ? "TAP TO STOP" : "");
  if (state == State::Running) {
    shownLeft = minutesLeft();
    MossSlab::drawFocus(renderer, {task.empty() ? "Just focus" : task.c_str(), shownLeft, planned, stopAskedMs != 0});
    // Fast refresh once a minute. A clean one first, for the new black slab, and every ten after.
    renderer.displayBuffer(fastRenders++ % 10 == 0 ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
    return;
  }

  char detail[64];
  if (saveFailed) {
    snprintf(detail, sizeof(detail), "Could not save to the focus log.");
  } else if (earned == 0) {
    snprintf(detail, sizeof(detail), "Under a minute, so no XP.");
  } else if (finished) {
    snprintf(detail, sizeof(detail), "%d for the minutes, %d for finishing.", minutesDone, MossFocusLog::FINISH_BONUS);
  } else {
    snprintf(detail, sizeof(detail), "Your minutes still count.");
  }
  MossSlab::drawFocusDone(
      renderer,
      {finished ? "Block done" : "Stopped", detail, earned, {stats.level, stats.xpInLevel, stats.xpForLevel, 0, 0}});
  renderer.displayBuffer(HalDisplay::HALF_REFRESH);
}
#endif

void MossFocusTimerActivity::render(RenderLock&&) {
#if FREEINK_CAP_TOUCH
  if (MossSlab::active(renderer, mappedInput.hasTouch())) {
    renderSlab();
    return;
  }
#endif
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  const int textH = renderer.getLineHeight(NOTOSANS_16_FONT_ID);
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
  const int column = std::min(width - 80, 620);
  const int left = (width - column) / 2;
  char line[96];

  renderer.clearScreen();
  renderer.drawText(SMALL_FONT_ID, left, 12, "Focus", true, EpdFontFamily::BOLD);
  const std::string taskLine = fit(renderer, NOTOSANS_16_FONT_ID, task.empty() ? "Just focus" : task, column);

  if (state == State::Running) {
    const unsigned long elapsed = millis() - startMs;
    const unsigned long total = static_cast<unsigned long>(planned) * MINUTE_MS;
    shownLeft = minutesLeft();

    const bool shortScreen = UITheme::shortScreen();
    const int digitH = shortScreen ? DIGIT_H_SHORT : DIGIT_H;
    int y = shortScreen ? 24 : 12 + smallH + 16;
    renderer.drawCenteredText(NOTOSANS_16_FONT_ID, y, taskLine.c_str(), true, EpdFontFamily::BOLD);
    y += textH + (shortScreen ? 10 : 24);
    drawNumber(renderer, width / 2, y, digitH, shownLeft);
    y += digitH + (shortScreen ? 4 : 16);
    renderer.drawCenteredText(NOTOSANS_16_FONT_ID, y, shownLeft == 1 ? "minute left" : "minutes left");
    y += textH + (shortScreen ? 4 : 20);
    // Progress bar: filled part is time already focused.
    const int barH = 14;
    renderer.drawRect(left, y, column, barH);
    const int filled = static_cast<int>(static_cast<uint64_t>(column - 4) * elapsed / total);
    renderer.fillRect(left + 2, y + 2, std::min(filled, column - 4), barH - 4);

    const char* hint = stopAskedMs != 0         ? "Once more to stop. Your minutes still count."
                       : mappedInput.hasTouch() ? "Back or tap: stop early"
                                                : "Esc: stop early";
    renderer.drawCenteredText(SMALL_FONT_ID, height - smallH - 10, hint, true,
                              stopAskedMs != 0 ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
    // Fast refresh once a minute, with a full clean every ten to clear ghosting.
    renderer.displayBuffer(++fastRenders % 10 == 0 ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
    return;
  }

  // Done: what the block earned and where the level stands.
  int y = height / 2 - 2 * textH - 20;
  if (finished) {
    snprintf(line, sizeof(line), "Block done: %d min", minutesDone);
  } else {
    snprintf(line, sizeof(line), "Stopped after %d min", minutesDone);
  }
  renderer.drawCenteredText(NOTOSANS_18_FONT_ID, y, line, true, EpdFontFamily::BOLD);
  y += renderer.getLineHeight(NOTOSANS_18_FONT_ID) + 12;
  if (saveFailed) {
    snprintf(line, sizeof(line), "Could not save to the focus log.");
  } else if (earned == 0) {
    snprintf(line, sizeof(line), "Less than a minute, so no XP this time.");
  } else if (finished) {
    snprintf(line, sizeof(line), "+%d XP (%d for minutes, %d for finishing)", earned, minutesDone,
             MossFocusLog::FINISH_BONUS);
  } else {
    snprintf(line, sizeof(line), "+%d XP", earned);
  }
  renderer.drawCenteredText(NOTOSANS_16_FONT_ID, y, line);
  y += textH + 24;
  snprintf(line, sizeof(line), "Level %d  -  %d of %d XP to level %d", stats.level, stats.xpInLevel, stats.xpForLevel,
           stats.level + 1);
  renderer.drawCenteredText(NOTOSANS_16_FONT_ID, y, line, true, EpdFontFamily::BOLD);
  y += textH + 10;
  const int barH = 14;
  renderer.drawRect(left, y, column, barH);
  renderer.fillRect(left + 2, y + 2, (column - 4) * stats.xpInLevel / std::max(1, stats.xpForLevel), barH - 4);
  renderer.drawCenteredText(SMALL_FONT_ID, height - smallH - 10,
                            mappedInput.hasTouch() ? "Tap or press any button to go back" : "Enter: go back");
  renderer.displayBuffer(HalDisplay::HALF_REFRESH);
}
