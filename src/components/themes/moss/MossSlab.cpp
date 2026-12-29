#include "MossSlab.h"

#if FREEINK_CAP_TOUCH

#include <FreeInkUI.h>
#include <Utf8.h>

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

#include "MossDigits.h"
#include "MossDrawIcon.h"
#include "components/HeaderBackTapTarget.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace MossSlab {
namespace {
constexpr int MIN_W = 760;
constexpr int MIN_H = 480;
constexpr int RULE = 4;
constexpr int TODAY_SLAB_W = 322;
constexpr int FOCUS_SLAB_W = 410;
constexpr int PAD = 18;
constexpr int BIG_STEP = 86;  // line step of the 44 pt face

// Draws with the baseline at `y`, so faces of different sizes line up.
void textAt(const GfxRenderer& r, const int font, const int x, const int y, const char* text, const bool black) {
  r.drawText(font, x, y - r.getFontAscenderSize(font), text, black);
}

void textRight(const GfxRenderer& r, const int font, const int right, const int y, const char* text, const bool black) {
  textAt(r, font, right - r.getTextWidth(font, text), y, text, black);
}

void box(const GfxRenderer& r, const int x, const int y, const int size, const int line, const bool filled,
         const bool ink = true) {
  if (filled) {
    r.fillRect(x, y, size, size, ink);
  } else {
    r.drawRect(x, y, size, size, line, ink);
  }
}

// How many of `boxes` boxes to fill for `value` of `total`. Any progress fills
// one box, and only a full count fills them all.
constexpr int filledBoxes(const int value, const int total, const int boxes) {
  if (value <= 0 || total <= 0) return 0;
  if (value >= total) return boxes;
  return std::clamp(value * boxes / total, 1, std::max(1, boxes - 1));
}

// True when the face has every letter of `text`. Other text is drawn in the UI
// font, which knows more scripts and can use an SD card font for the rest.
bool covers(const GfxRenderer& r, const int font, const char* text) {
  const auto face = r.getFontMap().find(font);
  if (face == r.getFontMap().end()) return false;
  const auto* p = reinterpret_cast<const uint8_t*>(text);
  while (const uint32_t cp = utf8NextCodepoint(&p)) {
    if (!face->second.hasCodepoint(cp)) return false;
  }
  return true;
}

// Whitens half the ink in a checker pattern. It reads as gray and keeps the fast black-and-white refresh.
void fade(const GfxRenderer& r, const int x, const int y, const int w, const int h) {
  for (int py = y; py < y + h; ++py) {
    for (int px = x + ((x + py) & 1); px < x + w; px += 2) r.drawPixel(px, py, false);
  }
}

// True when `text` takes at most `maxLines` lines and no word is wider than a line.
bool fitsIn(const GfxRenderer& r, const int font, const std::string& text, const int width, const int maxLines) {
  int lines = 1;
  int used = 0;
  const int space = r.getSpaceWidth(font);
  for (size_t from = 0; from < text.size();) {
    size_t to = text.find(' ', from);
    if (to == std::string::npos) to = text.size();
    const int w = r.getTextWidth(font, text.substr(from, to - from).c_str());
    from = to + 1;
    if (w > width) return false;
    if (used > 0 && used + space + w > width) {
      if (++lines > maxLines) return false;
      used = w;
    } else {
      used += (used > 0 ? space : 0) + w;
    }
  }
  return true;
}

// Draws `text` in the largest face that fits `area`, or in the smallest one that has its letters, cut with "...".
void drawHuge(const GfxRenderer& r, const Rect& area, const char* text, const bool black) {
  struct Face {
    int font;
    int step;      // line step, tighter than the font's own
    int baseline;  // of the first line, from the top of the area
  };
  static constexpr Face FACES[] = {{SLAB_44_FONT_ID, BIG_STEP, 72},
                                   {SLAB_30_FONT_ID, 62, 54},
                                   {SLAB_23_FONT_ID, 50, 42},
                                   {SLAB_17_FONT_ID, 40, 32},
                                   {UI_12_FONT_ID, 34, 32}};
  for (const Face& face : FACES) {
    const int maxLines = std::max(1, area.h / face.step);
    const bool last = &face == std::end(FACES) - 1;
    if (!last && !covers(r, face.font, text)) continue;
    if (!last && face.font != SLAB_17_FONT_ID && !fitsIn(r, face.font, text, area.w, maxLines)) continue;
    int y = area.y + face.baseline;
    for (const auto& line : r.wrappedText(face.font, text, area.w, maxLines)) {
      textAt(r, face.font, area.x, y, line.c_str(), black);
      y += face.step;
    }
    return;
  }
}

int numberWidth(const char* digits) {
  int w = 0;
  for (; *digits; ++digits) w += MossDigits::ADVANCE[*digits - '0'];
  return w;
}

// Huge white digits centered in the slab. Three digits are squeezed to fit its width.
void drawNumber(const GfxRenderer& r, const Rect& slab, const int value) {
  char digits[8];
  snprintf(digits, sizeof(digits), "%d", std::clamp(value, 0, 999));
  const int natural = numberWidth(digits);
  const int width = std::min(natural, slab.w - 2 * PAD);
  const int left = slab.x + (slab.w - width) / 2;
  const int top = slab.bottom() - 12 - MossDigits::HEIGHT;
  int advance = 0;
  for (const char* c = digits; *c; ++c) {
    const int d = *c - '0';
    int y = top;
    for (int i = MossDigits::START[d]; i < MossDigits::START[d + 1];) {
      const int rows = MossDigits::BANDS[i++];
      for (int runs = MossDigits::BANDS[i++]; runs > 0; --runs, i += 2) {
        const int x0 = left + (advance + MossDigits::BANDS[i]) * width / natural;
        const int x1 = left + (advance + MossDigits::BANDS[i + 1]) * width / natural;
        r.fillRect(x0, y, x1 - x0, rows, false);
      }
      y += rows;
    }
    advance += MossDigits::ADVANCE[d];
  }
}

// One box for each planned minute in rows of 5, 10 or 15, filled when done.
void drawMinutes(const GfxRenderer& r, const Rect& area, const int done, const int planned) {
  const int cols = planned <= 25 ? 5 : planned <= 90 ? 10 : 15;
  const int rows = (planned + cols - 1) / cols;
  const int pitch = std::min({area.w / cols, area.h / std::max(1, rows), 44});
  const int size = pitch - std::max(2, pitch * 8 / 44);
  const int line = size > 30 ? 4 : size > 20 ? 3 : 2;
  for (int i = 0; i < planned; ++i) {
    box(r, area.x + i % cols * pitch, area.y + i / cols * pitch, size, line, i < done);
  }
}

Rect focusSlab(const GfxRenderer& r) { return {0, BAR_H, FOCUS_SLAB_W, r.getScreenHeight() - BAR_H}; }

// Slab with a small heading and one huge number.
void drawNumberSlab(const GfxRenderer& r, const char* heading, const int value) {
  const Rect slab = focusSlab(r);
  r.fillRect(slab.x, slab.y, slab.w, slab.h);
  r.fillRect(slab.x, slab.y, slab.w, 1, false);
  textAt(r, SLAB_MONO_FONT_ID, 20, slab.y + 36, heading, false);
  drawNumber(r, slab, value);
}
}  // namespace

bool active(const GfxRenderer& r, const bool hasTouch) {
  return hasTouch && r.getScreenWidth() >= MIN_W && r.getScreenHeight() >= MIN_H;
}

void drawBar(const GfxRenderer& r, const char* title, const char* right, const bool back) {
  const int width = r.getScreenWidth();
  constexpr int BASELINE = 24;
  r.fillRect(0, 0, width, BAR_H);
  if (back) {
    for (int i = 0; i < 3; ++i) {
      r.drawLine(21 + i, 9, 14 + i, 16, false);
      r.drawLine(14 + i, 16, 21 + i, 23, false);
    }
    HeaderBackTapTarget::set(0, 0, 48, BAR_H);
  } else {
    HeaderBackTapTarget::clear();
  }
  textAt(r, SLAB_MONO_FONT_ID, back ? 40 : 14, BASELINE, title, false);

  // The shared header knows the clock and battery settings.
  freeink::ui::HeaderProps header;
  GUI.applyHeaderStatus(r, header);
  const auto& battery = header.status.battery;
  constexpr int BATTERY_W = 23;
  int x = width - 14 - BATTERY_W;
  r.drawRect(x, 11, 21, 12, false);
  r.fillRect(x + 21, 14, 2, 6, false);
  r.fillRect(x + 2, 13, 17 * battery.percent / 100, 8, false);
  x -= 12;
  char text[48];
  snprintf(text, sizeof(text), "%s%s%s%s%s%s", right, *right ? "  " : "",
           header.status.clockText ? header.status.clockText : "", header.status.clockText ? "  " : "",
           battery.charging ? "+" : "", battery.label ? battery.label : "");
  std::string line = text;
  while (!line.empty() && line.back() == ' ') line.pop_back();
  textRight(r, SLAB_MONO_FONT_ID, x, BASELINE, line.c_str(), false);
}

void drawBook(const GfxRenderer& r, const Rect& slab, const char* title, const int progress, const bool selected) {
  constexpr int BOXES = 14;
  constexpr int BOX = 20;
  constexpr int PITCH = 24;
  r.fillRect(slab.x, slab.y, slab.w, slab.h);
  r.fillRect(slab.x, slab.y, slab.w, 1, false);
  if (selected) r.fillRect(slab.x, slab.y, 8, slab.h - 8, false);
  const int x = slab.x + 20;
  const int boxY = slab.bottom() - 54;
  drawHuge(r, {x, slab.y + 14, slab.w - 40, boxY - slab.y - 24}, title, false);
  if (progress < 0) return;
  const int filled = filledBoxes(progress, 100, BOXES);
  for (int i = 0; i < BOXES; ++i) box(r, x + i * PITCH, boxY, BOX, 2, i < filled, false);
  char percent[8];
  snprintf(percent, sizeof(percent), "%d%%", std::min(progress, 100));
  textRight(r, SLAB_30_FONT_ID, slab.right() - 18, boxY + BOX + 10, percent, false);
}

void drawMenuRow(const GfxRenderer& r, const Rect& row, const char* text, const freeink::Icon* icon,
                 const bool selected, const bool ruleBelow) {
  if (selected) r.fillRect(row.x + 8, row.y + 4, row.w - 16, row.h - 8);
  if (icon) mossDrawIcon(r, *icon, row.x + 30, row.y + (row.h - icon->h) / 2, !selected);
  const int x = row.x + 84;
  const int width = row.right() - 20 - x;
  const bool big = r.getTextWidth(SLAB_30_FONT_ID, text) <= width && covers(r, SLAB_30_FONT_ID, text);
  const int font = big ? SLAB_30_FONT_ID : SLAB_23_FONT_ID;
  // Half the height of a capital brings the baseline below the middle of the row.
  textAt(r, font, x, row.y + row.h / 2 + (big ? 23 : 18), r.truncatedText(font, text, width).c_str(), !selected);
  if (ruleBelow) r.fillRect(row.x + 20, row.bottom() - RULE / 2, row.w - 40, RULE);
}

Rect TodayLayout::iconCell(const int index, const int count) const {
  const int left = icons.x + icons.w * index / count;
  return {left, icons.y, icons.x + icons.w * (index + 1) / count - left, icons.h};
}

TodayLayout todayLayout(const GfxRenderer& r) {
  const int width = r.getScreenWidth();
  const int height = r.getScreenHeight();
  constexpr int STATS_H = 104;
  constexpr int ICONS_H = 68;
  constexpr int BUTTON_H = 62;
  TodayLayout l;
  l.slab = {0, BAR_H, TODAY_SLAB_W, height - BAR_H};
  l.button = {PAD, height - 20 - BUTTON_H, TODAY_SLAB_W - 2 * PAD, BUTTON_H};
  const int x = TODAY_SLAB_W;
  const int w = width - x;
  l.stats = {x, height - STATS_H, w, STATS_H};
  l.icons = {x, l.stats.y - RULE - ICONS_H, w, ICONS_H};
  const int listTop = BAR_H + 4;
  l.list = {x, listTop, w, (l.icons.y - RULE - listTop) / ROW_H * ROW_H};
  return l;
}

void drawSlab(const GfxRenderer& r, const TodayLayout& layout, const char* label, const char* count, const char* text,
              const char* button) {
  const Rect& s = layout.slab;
  r.fillRect(s.x, s.y, s.w, s.h);
  r.fillRect(s.x, s.y, s.w, 1, false);
  textAt(r, SLAB_MONO_FONT_ID, 20, s.y + 38, label, false);
  textRight(r, SLAB_MONO_FONT_ID, s.right() - 20, s.y + 38, count, false);
  const int top = s.y + 54;
  drawHuge(r, {PAD, top, s.w - 2 * PAD, layout.button.y - top - 12}, text, false);
  if (!button) return;
  const Rect& b = layout.button;
  r.fillRect(b.x, b.y, b.w, b.h, false);
  textAt(r, SLAB_23_FONT_ID, b.x + (b.w - r.getTextWidth(SLAB_23_FONT_ID, button)) / 2, b.y + 47, button, true);
}

void drawRow(const GfxRenderer& r, const TodayLayout& layout, const int position, const Row& row) {
  const int x = layout.list.x + 16;
  const int y = layout.list.y + position * ROW_H;
  const int right = layout.list.right() - 14 - row.cutRight;
  const int baseline = y + 37;
  constexpr int BOX = 26;
  const int boxY = y + 12;
  const bool ink = !row.selected;
  if (row.selected) r.fillRect(layout.list.x, y, layout.list.w - row.cutRight, ROW_H);

  int textX = x + 40;
  if (row.add) {
    r.fillRect(x, boxY + 10, BOX, 5, ink);
    r.fillRect(x + 11, boxY, 5, BOX, ink);
  } else if (row.done) {
    r.fillRect(x, boxY, BOX, BOX, ink);
    r.drawLine(x + 6, boxY + 12, x + 11, boxY + 17, 4, !ink);
    r.drawLine(x + 11, boxY + 17, x + 20, boxY + 6, 4, !ink);
  } else {
    r.drawRect(x, boxY, BOX, BOX, 3, ink);
  }
  if (row.number > 0) {
    const char digit[2] = {static_cast<char>('0' + row.number), '\0'};
    textAt(r, SLAB_17_FONT_ID, textX, baseline, digit, ink);
    textX += 24;
  }
  const int font = covers(r, SLAB_17_FONT_ID, row.text) ? SLAB_17_FONT_ID : UI_12_FONT_ID;
  const std::string text = r.truncatedText(font, row.text, right - textX);
  textAt(r, font, textX, baseline, text.c_str(), ink);
  if (row.done) {
    const int w = r.getTextWidth(font, text.c_str());
    if (ink) fade(r, textX, y + 2, w, ROW_H - 4);
    r.fillRect(textX, y + 24, w, 3, ink);
  }
  if (row.ruleAbove) r.fillRect(layout.list.x, y - RULE / 2, layout.list.w, RULE);
}

void drawStats(const GfxRenderer& r, const Rect& area, const Stats& stats) {
  constexpr int BOX = 21;
  constexpr int PITCH = 27;
  constexpr int LINE = 3;
  const int x = area.x + 16;
  const int boxesX = area.x + 140;
  int baseline = area.y + 40;
  char line[16];
  snprintf(line, sizeof(line), "Level %d", stats.level);
  textAt(r, SLAB_17_FONT_ID, x, baseline, line, true);
  const int xpBoxes = filledBoxes(stats.xp, stats.xpForLevel, STATUS_BOXES);
  for (int i = 0; i < STATUS_BOXES; ++i) box(r, boxesX + i * PITCH, baseline - 23, BOX, LINE, i < xpBoxes);
  if (stats.routineSteps <= 0) return;

  baseline += 42;
  textAt(r, SLAB_17_FONT_ID, x, baseline, "Routines", true);
  const int steps = std::min(stats.routineSteps, STATUS_BOXES);
  const int filled = filledBoxes(stats.routinesDone, stats.routineSteps, steps);
  for (int i = 0; i < steps; ++i) box(r, boxesX + i * PITCH, baseline - 23, BOX, LINE, i < filled);
}

void drawFrame(const GfxRenderer& r, const TodayLayout& layout, const int iconCount) {
  r.fillRect(layout.icons.x, layout.icons.y - RULE, layout.icons.w, RULE);
  r.fillRect(layout.icons.x, layout.icons.bottom(), layout.icons.w, RULE);
  for (int i = 1; i < iconCount; ++i) {
    r.fillRect(layout.iconCell(i, iconCount).x - 1, layout.icons.y, 3, layout.icons.h);
  }
}

void drawFocus(const GfxRenderer& r, const FocusView& view) {
  const int width = r.getScreenWidth();
  const int height = r.getScreenHeight();
  drawNumberSlab(r, view.left == 1 ? "MINUTE LEFT" : "MINUTES LEFT", view.left);

  const int x = FOCUS_SLAB_W + 24;
  drawHuge(r, {x, 46, width - x - PAD, 2 * BIG_STEP}, view.task, true);

  const int top = height - 240;
  if (view.askingToStop) {
    // Covers the minutes until the question is answered or times out.
    r.fillRect(FOCUS_SLAB_W + 1, top, width - FOCUS_SLAB_W - 1, height - top);
    r.fillRect(FOCUS_SLAB_W + 1, top, 3, height - top, false);
    textAt(r, SLAB_44_FONT_ID, x, top + 90, "Stop early?", false);
    textAt(r, SLAB_17_FONT_ID, x, top + 144, "Tap once more to stop.", false);
    textAt(r, SLAB_17_FONT_ID, x, top + 188, "Your minutes still count.", false);
    return;
  }
  const int done = view.planned - view.left;
  drawMinutes(r, {x, top, 260, 220}, done, view.planned);
  char count[8];
  snprintf(count, sizeof(count), "%d", done);
  textRight(r, SLAB_MONO_FONT_ID, width - PAD, height - 110, "DONE", true);
  textRight(r, SLAB_44_FONT_ID, width - PAD, height - 28, count, true);
}

void drawFocusDone(const GfxRenderer& r, const FocusDoneView& view) {
  const int width = r.getScreenWidth();
  const int height = r.getScreenHeight();
  drawNumberSlab(r, "XP EARNED", view.xp);
  const int x = FOCUS_SLAB_W + 24;
  drawHuge(r, {x, 46, width - x - PAD, BIG_STEP}, view.title, true);
  int y = 186;
  for (const auto& line : r.wrappedText(SLAB_17_FONT_ID, view.detail, width - x - PAD, 2)) {
    textAt(r, SLAB_17_FONT_ID, x, y, line.c_str(), true);
    y += 42;
  }
  r.fillRect(FOCUS_SLAB_W, 260, width - FOCUS_SLAB_W, RULE);
  char line[40];
  snprintf(line, sizeof(line), "Level %d", view.stats.level);
  textAt(r, SLAB_23_FONT_ID, x, 320, line, true);
  constexpr int PITCH = 29;
  const int filled = filledBoxes(view.stats.xp, view.stats.xpForLevel, STATUS_BOXES);
  for (int i = 0; i < STATUS_BOXES; ++i) box(r, x + i * PITCH, 342, 23, 3, i < filled);
  snprintf(line, sizeof(line), "%d of %d XP to level %d", view.stats.xp, view.stats.xpForLevel, view.stats.level + 1);
  textAt(r, SLAB_17_FONT_ID, x, 408, line, true);
  textRight(r, SLAB_MONO_FONT_ID, width - PAD, height - 18, "TAP TO GO BACK", true);
}

}  // namespace MossSlab

#endif  // FREEINK_CAP_TOUCH
