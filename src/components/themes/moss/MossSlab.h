#pragma once

#include <BoardConfig.h>
#include <GfxRenderer.h>

#include "Icon.h"

// The Slab look of Moss: a black title bar, a black slab with the one thing to
// do in huge letters, and hard 4 px rules. It only draws; the activities own the
// data and the input. Built for touch boards only, so its fonts cost no flash
// on the others.
#if FREEINK_CAP_TOUCH
namespace MossSlab {

struct Rect {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
  int right() const { return x + w; }
  int bottom() const { return y + h; }
};

constexpr int BAR_H = 34;
constexpr int ROW_H = 50;
constexpr int STATUS_BOXES = 12;

// True on a touch board whose screen is large enough for this look.
bool active(const GfxRenderer& r, bool hasTouch);

// The title bar, with a back chevron on the left and `right`, the clock and the battery on the right.
void drawBar(const GfxRenderer& r, const char* title, const char* right, bool back = true);

// The open book on the home screen. `progress` is a percentage, or negative when unknown.
void drawBook(const GfxRenderer& r, const Rect& slab, const char* title, int progress, bool selected);
void drawMenuRow(const GfxRenderer& r, const Rect& row, const char* text, const freeink::Icon* icon, bool selected,
                 bool ruleBelow);

struct TodayLayout {
  Rect slab;    // the current task
  Rect button;  // inside the slab
  Rect list;    // whole rows of ROW_H
  Rect icons;   // one row of icon buttons
  Rect stats;   // level and routines
  Rect iconCell(int index, int count) const;
};
TodayLayout todayLayout(const GfxRenderer& r);

void drawSlab(const GfxRenderer& r, const TodayLayout& layout, const char* label, const char* count, const char* text,
              const char* button);  // no button when null

struct Row {
  const char* text = "";
  int number = 0;  // Top 3 slot, or 0
  bool add = false;
  bool done = false;
  bool selected = false;
  bool ruleAbove = false;  // between the Top 3 and Later
  int cutRight = 0;        // px covered by the swipe-to-delete button
};
void drawRow(const GfxRenderer& r, const TodayLayout& layout, int position, const Row& row);

struct Stats {
  int level = 1;
  int xp = 0;
  int xpForLevel = 1;
  int routinesDone = 0;
  int routineSteps = 0;
};
void drawStats(const GfxRenderer& r, const Rect& area, const Stats& stats);
void drawFrame(const GfxRenderer& r, const TodayLayout& layout, int iconCount);

struct FocusView {
  const char* task = "";
  int left = 0;  // minutes
  int planned = 0;
  bool askingToStop = false;
};
void drawFocus(const GfxRenderer& r, const FocusView& view);

struct FocusDoneView {
  const char* title = "";
  const char* detail = "";
  int xp = 0;
  Stats stats;
};
void drawFocusDone(const GfxRenderer& r, const FocusDoneView& view);

}  // namespace MossSlab
#endif  // FREEINK_CAP_TOUCH
