#pragma once

// Terminal 002 wiring. The CrowPanel pins are from Elecrow's 5.79" examples;
// the wheel and battery gauge are the deck's own, on the expansion header.
namespace board {
constexpr int PANEL_POWER = 7;
constexpr int PANEL_SCK = 12;
constexpr int PANEL_MOSI = 11;
constexpr int PANEL_CS = 45;
constexpr int PANEL_DC = 46;
constexpr int PANEL_RST = 47;
constexpr int PANEL_BUSY = 48;

constexpr int CARD_POWER = 42;
constexpr int CARD_SCK = 39;
constexpr int CARD_MISO = 13;
constexpr int CARD_MOSI = 40;
constexpr int CARD_CS = 10;

constexpr int KEY_MENU = 2;
constexpr int KEY_EXIT = 1;
constexpr int KNOB_UP = 6;
constexpr int KNOB_DOWN = 4;
constexpr int KNOB_PUSH = 5;

constexpr int WHEEL_A = 9;
constexpr int WHEEL_B = 17;
constexpr int WHEEL_PUSH = 44;  // also the USB serial receive line, idle high
constexpr int WHEEL_STEPS = 4;  // signal changes for one click

constexpr int GAUGE_SDA = 15;
constexpr int GAUGE_SCL = 21;
constexpr int GAUGE_ADDRESS = 0x36;  // MAX17048
}  // namespace board
