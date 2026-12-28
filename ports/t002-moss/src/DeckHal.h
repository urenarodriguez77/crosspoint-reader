#pragma once

#include <cstdint>

// What the deck adds to the shared hardware layer (HalGPIO, HalDisplay, HalPowerManager).
namespace deck {
// Points the SDK's board profile at the deck's card slot and screen. Call before anything else.
void setUpBoard();

enum class MenuKey { None, Pressed, Held };
// What the MENU key did since the last call.
MenuKey takeMenuKey();

// Presses and lets go of a HalGPIO button, for keys typed on the keyboard.
void press(uint8_t button);

// Cleans the ghosts fast refreshes leave, once there are enough of them. Hold the render lock.
void cleanPanelIfNeeded();
// millis() of the last change on the panel. Moss repaints for typing, not on its own.
uint32_t lastPaintMs();
// Shows what is drawn and powers the panel off.
void parkPanel();
// Deep sleep until MENU, EXIT or the knob is pressed. Does not return.
[[noreturn]] void deepSleep();
}  // namespace deck
