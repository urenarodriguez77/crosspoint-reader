// HalGPIO on the deck: EXIT is Back, the knob and the wheel are Up, Down and Confirm.

#include <HalGPIO.h>
#include <Wire.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>

#include "Board.h"
#include "DeckHal.h"

namespace {
constexpr uint32_t DEBOUNCE_MS = 15;
constexpr uint32_t MENU_HOLD_MS = 1000;
constexpr int WAKE_PINS[] = {board::KEY_MENU, board::KEY_EXIT, board::KNOB_PUSH};

struct Contact {
  int pin;
  uint8_t button;
  bool down = false;
  bool seenUp = false;  // a line that is low from the start is not a key
  uint32_t changedMs = 0;
};
Contact contacts[] = {{board::KEY_EXIT, HalGPIO::BTN_BACK},
                      {board::KNOB_UP, HalGPIO::BTN_UP},
                      {board::KNOB_DOWN, HalGPIO::BTN_DOWN},
                      {board::KNOB_PUSH, HalGPIO::BTN_CONFIRM},
                      {board::WHEEL_PUSH, HalGPIO::BTN_CONFIRM}};
Contact menu{board::KEY_MENU, 0};

uint8_t down = 0;
uint8_t pressed = 0;
uint8_t released = 0;
uint32_t pressedMs = 0;
uint32_t heldMs = 0;
uint8_t clicked = 0;  // a wheel click or typed key, held down for this pass
uint8_t typed[8];     // buttons waiting for press()
uint8_t typedCount = 0;
uint32_t menuDownMs = 0;
bool menuHeldSent = false;
deck::MenuKey menuKey = deck::MenuKey::None;

// True when the debounced state changed.
bool read(Contact& c) {
  const bool now = gpio_get_level(static_cast<gpio_num_t>(c.pin)) == 0;
  if (!now) c.seenUp = true;
  if (!c.seenUp || now == c.down) {
    c.changedMs = millis();
    return false;
  }
  if (millis() - c.changedMs < DEBOUNCE_MS) return false;
  c.down = now;
  return true;
}

volatile int wheelSteps = 0;
void IRAM_ATTR onWheel() {
  // Old and new state of both signals give +1, -1 or (for a bounce) 0.
  static DRAM_ATTR const int8_t STEP[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
  static uint8_t state = 3;
  const int now = gpio_get_level(static_cast<gpio_num_t>(board::WHEEL_A)) << 1 |
                  gpio_get_level(static_cast<gpio_num_t>(board::WHEEL_B));
  state = static_cast<uint8_t>((state << 2 | now) & 15);
  wheelSteps = wheelSteps + STEP[state];
}

// One click of the wheel as a button: 0 when it did not turn that far.
uint8_t wheelClick() {
  static int used = 0;
  const int turned = wheelSteps - used;
  if (turned >= board::WHEEL_STEPS) {
    used += board::WHEEL_STEPS;
    return 1 << HalGPIO::BTN_DOWN;
  }
  if (turned <= -board::WHEEL_STEPS) {
    used -= board::WHEEL_STEPS;
    return 1 << HalGPIO::BTN_UP;
  }
  return 0;
}
}  // namespace

HalGPIO gpio;

void HalGPIO::begin() {
  // After deep sleep these pins still belong to the wake-up circuit.
  gpio_deep_sleep_hold_dis();
  for (const int pin : WAKE_PINS) rtc_gpio_deinit(static_cast<gpio_num_t>(pin));
  pinMode(menu.pin, INPUT_PULLUP);
  // The wheel's push shares the serial line, so it is read without changing its pin.
  for (const auto& c : contacts) {
    if (c.pin != board::WHEEL_PUSH) pinMode(c.pin, INPUT_PULLUP);
  }
  pinMode(board::WHEEL_A, INPUT_PULLUP);
  pinMode(board::WHEEL_B, INPUT_PULLUP);
  attachInterrupt(board::WHEEL_A, onWheel, CHANGE);
  attachInterrupt(board::WHEEL_B, onWheel, CHANGE);
  Wire.begin(board::GAUGE_SDA, board::GAUGE_SCL);
}

void HalGPIO::update() {
  uint8_t now = 0;
  for (auto& c : contacts) {
    read(c);
    if (c.down) now |= 1 << c.button;
  }
  // A click is a press in one pass and its release in the next.
  if (clicked != 0) {
    clicked = 0;
  } else if (typedCount > 0) {
    clicked = 1 << typed[0];
    memmove(typed, typed + 1, --typedCount);
  } else {
    clicked = wheelClick();
  }
  now |= clicked;

  pressed = now & ~down;
  released = down & ~now;
  down = now;
  if (pressed != 0) pressedMs = millis();
  heldMs = millis() - pressedMs;

  if (read(menu)) {
    if (!menu.down && !menuHeldSent) menuKey = deck::MenuKey::Pressed;
    menuHeldSent = false;
    menuDownMs = millis();
  } else if (menu.down && !menuHeldSent && millis() - menuDownMs >= MENU_HOLD_MS) {
    menuKey = deck::MenuKey::Held;
    menuHeldSent = true;
  }
}

bool HalGPIO::isPressed(const uint8_t b) const { return (down >> b & 1) != 0; }
bool HalGPIO::wasPressed(const uint8_t b) const { return (pressed >> b & 1) != 0; }
bool HalGPIO::wasReleased(const uint8_t b) const { return (released >> b & 1) != 0; }
bool HalGPIO::wasAnyPressed() const { return pressed != 0; }
bool HalGPIO::wasAnyReleased() const { return released != 0; }
unsigned long HalGPIO::getHeldTime() const { return heldMs; }

void deck::press(const uint8_t button) {
  if (typedCount < sizeof(typed)) typed[typedCount++] = button;
}

deck::MenuKey deck::takeMenuKey() {
  const MenuKey key = menuKey;
  menuKey = MenuKey::None;
  return key;
}

void deck::deepSleep() {
  // A key still held would wake the deck at once.
  while (menu.down || down != 0) {
    gpio.update();
    delay(5);
  }
  uint64_t pins = 0;
  for (const int pin : WAKE_PINS) {
    rtc_gpio_pullup_en(static_cast<gpio_num_t>(pin));
    rtc_gpio_pulldown_dis(static_cast<gpio_num_t>(pin));
    pins |= 1ULL << pin;
  }
  // Card power off, and kept off: begin() of the card driver lets go of the pin.
  constexpr auto CARD_POWER = static_cast<gpio_num_t>(board::CARD_POWER);
  gpio_set_level(CARD_POWER, 0);
  gpio_hold_en(CARD_POWER);
  gpio_deep_sleep_hold_en();
  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
  esp_sleep_enable_ext1_wakeup(pins, ESP_EXT1_WAKEUP_ANY_LOW);
  esp_deep_sleep_start();
}

// The deck has no touch screen, Home key, page pads or power button.
bool HalGPIO::hasTouch() const { return false; }
bool HalGPIO::hasHomeKey() const { return false; }
bool HalGPIO::hasEdgeSideButtons() const { return false; }
bool HalGPIO::isXteinkDevice() const { return false; }
bool HalGPIO::isUsbConnected() const { return false; }
unsigned long HalGPIO::getPowerButtonHeldTime() const { return 0; }
bool HalGPIO::wasHomeKeyPressed() const { return false; }
bool HalGPIO::wasHomeKeyTapped() const { return false; }
bool HalGPIO::wasHomeKeyLongPressed() const { return false; }
bool HalGPIO::wasTouchTap(float&, float&) const { return false; }
bool HalGPIO::wasTouchDown(float&, float&) const { return false; }
bool HalGPIO::wasTouchReleased() const { return false; }
bool HalGPIO::isTouchTapCandidate(float&, float&, unsigned long&) const { return false; }
bool HalGPIO::isTouchHeldAt(float&, float&) const { return false; }
bool HalGPIO::wasTouchLongPress(float&, float&) const { return false; }
void HalGPIO::suppressTouchContact() {}
unsigned long HalGPIO::lastTouchHeldMs() const { return 0; }
bool HalGPIO::wasSwipe(float&, float&, float&, float&) const { return false; }
