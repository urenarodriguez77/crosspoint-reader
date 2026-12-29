#pragma once

#include <GfxRenderer.h>

#include "Icon.h"

// Draws a 1-bpp Moss icon (bit 0 = ink) at its native size.
inline void mossDrawIcon(const GfxRenderer& r, const freeink::Icon& icon, const int x, const int y,
                         const bool ink = true) {
  const int rowBytes = (icon.w + 7) / 8;
  for (int row = 0; row < icon.h; ++row) {
    for (int col = 0; col < icon.w; ++col) {
      if (((icon.bits[row * rowBytes + (col >> 3)] >> (7 - (col & 7))) & 1) == 0) r.drawPixel(x + col, y + row, ink);
    }
  }
}
