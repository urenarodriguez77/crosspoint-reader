#pragma once

#include <GfxRenderer.h>

#include "CrossPointSettings.h"

// Moss is held sideways. It turns the screen to landscape while open and back
// to portrait when it closes. The reader's "landscape clockwise" setting
// flips it; any other reader setting gives counter-clockwise.
namespace MossOrientation {
inline void enter(GfxRenderer& renderer) {
  renderer.setOrientation(SETTINGS.orientation == CrossPointSettings::ORIENTATION::LANDSCAPE_CW
                              ? GfxRenderer::Orientation::LandscapeClockwise
                              : GfxRenderer::Orientation::LandscapeCounterClockwise);
}
inline void leave(GfxRenderer& renderer) { renderer.setOrientation(GfxRenderer::Orientation::Portrait); }
}  // namespace MossOrientation
