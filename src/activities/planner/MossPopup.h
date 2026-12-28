#pragma once

#include <BlePageTurner.h>

#include <functional>

#include "MappedInputManager.h"
#include "components/OptionPopup.h"

namespace MossPopup {
// OptionPopup takes touch and buttons; this adds the Bluetooth keyboard's arrows,
// Enter and Esc. True while the popup owns the input.
inline bool input(OptionPopup& popup, MappedInputManager& input, const std::function<void()>& requestUpdate) {
  if (!popup.isActive()) return false;
  bleturner::TypedKey key;
  while (bleturner::popTypedKey(key)) {
    using S = bleturner::TypedSpecial;
    const bool chosen = key.special == S::Enter;
    popup.handleButtons(key.special == S::Up, key.special == S::Down, chosen, key.special == S::Escape, requestUpdate);
    // The choice may have opened another popup or screen; its keys come next time.
    if (chosen || !popup.isActive()) return true;
  }
  return popup.handleInput(input, requestUpdate);
}
}  // namespace MossPopup
