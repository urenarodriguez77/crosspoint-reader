// World building for Terminal 002: panel, knob, wheel, keyboard and battery.
// The app itself is in WorldApp.

#include <Arduino.h>
#include <BleKeyboardHost.h>
#include <GxEPD2_EPD.h>
#include <SPI.h>
#include <Wire.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <gdey/GxEPD2_579_GDEY0579T93.h>

#include <deque>
#include <memory>

#include "Board.h"
#include "CardFiles.h"
#include "WorldApp.h"

#ifndef T002_FLIP
#define T002_FLIP 0
#endif

namespace {
constexpr uint32_t SLEEP_AFTER_MS = 15 * 60 * 1000;
constexpr uint32_t SCAN_MS = 8000;
// Fast refreshes leave ghosts. Clean them on a change of screen, or in a pause.
constexpr int CLEAN_ON_CHANGE = 12;
constexpr int CLEAN_IN_PAUSE = 40;
constexpr uint32_t PAUSE_MS = 3000;

GxEPD2_579_GDEY0579T93 panel(board::PANEL_CS, board::PANEL_DC, board::PANEL_RST, board::PANEL_BUSY);
SPIClass panelSpi(FSPI);
CardFiles files;
std::unique_ptr<WorldApp> app;
Canvas canvas;
uint8_t shown[Canvas::ROW_BYTES * Canvas::H];
int fastRefreshes = 0;
bool redraw = true;
uint32_t lastKeyMs = 0;

// --- Input ---------------------------------------------------------------------

std::deque<KeyPress> waiting;
constexpr size_t MAX_WAITING = 200;

void add(const KeyPress& key) {
  lastKeyMs = millis();
  if (waiting.size() < MAX_WAITING) waiting.push_back(key);
}

struct Button {
  int pin;
  Key key;
  Key held;  // sent instead after a long press; same as `key` when there is none
  uint32_t holdMs;
  bool down = false;
  bool sent = false;
  uint32_t since = 0;
};
// Long presses that are not keys for the app.
constexpr Key SCAN = static_cast<Key>(200);
constexpr Key FORGET = static_cast<Key>(201);

Button buttons[] = {
    {board::KEY_MENU, Key::Menu, SCAN, 1000},          {board::KEY_EXIT, Key::Escape, FORGET, 3000},
    {board::KNOB_UP, Key::Previous, Key::Previous, 0}, {board::KNOB_DOWN, Key::Next, Key::Next, 0},
    {board::KNOB_PUSH, Key::Enter, Key::Enter, 0},     {board::WHEEL_PUSH, Key::Enter, Key::Enter, 0},
};

void readButtons() {
  constexpr uint32_t DEBOUNCE_MS = 15;
  const uint32_t now = millis();
  for (auto& b : buttons) {
    const bool down = gpio_get_level(static_cast<gpio_num_t>(b.pin)) == 0;
    if (down && !b.down) {
      b.down = true;
      b.sent = false;
      b.since = now;
    } else if (down && !b.sent) {
      const bool hasHold = b.held != b.key;
      if (now - b.since >= (hasHold ? b.holdMs : DEBOUNCE_MS)) {
        add({b.held});
        b.sent = true;
      }
    } else if (!down && b.down) {
      if (!b.sent && now - b.since >= DEBOUNCE_MS) add({b.key});
      b.down = false;
    }
  }
}

volatile int wheelSteps = 0;
void IRAM_ATTR onWheel() {
  // Old and new state of both signals give +1, -1 or (for a bounce) 0.
  static const int8_t STEP[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
  static uint8_t state = 3;
  const int now = gpio_get_level(static_cast<gpio_num_t>(board::WHEEL_A)) << 1 |
                  gpio_get_level(static_cast<gpio_num_t>(board::WHEEL_B));
  state = static_cast<uint8_t>((state << 2 | now) & 15);
  wheelSteps = wheelSteps + STEP[state];
}

void readWheel() {
  static int used = 0;
  const int steps = wheelSteps;
  while (steps - used >= board::WHEEL_STEPS) {
    used += board::WHEEL_STEPS;
    add({Key::Next});
  }
  while (used - steps >= board::WHEEL_STEPS) {
    used -= board::WHEEL_STEPS;
    add({Key::Previous});
  }
}

bool translate(const freeink::KeyEvent& event, KeyPress& out) {
  using S = freeink::SpecialKey;
  constexpr uint8_t CTRL = 0x11;  // left or right
  out.ctrl = (event.mods & CTRL) != 0;
  if (event.ch != 0) {
    out.key = Key::Char;
    out.ch = event.ch;
    return true;
  }
  switch (event.special) {
    case S::Enter:
      out.key = Key::Enter;
      return true;
    case S::Backspace:
      out.key = Key::Backspace;
      return true;
    case S::Tab:
      out.key = Key::Tab;
      return true;
    case S::Escape:
      out.key = Key::Escape;
      return true;
    case S::Delete:
      out.key = Key::Delete;
      return true;
    case S::Left:
      out.key = Key::Left;
      return true;
    case S::Right:
      out.key = Key::Right;
      return true;
    case S::Up:
      out.key = Key::Up;
      return true;
    case S::Down:
      out.key = Key::Down;
      return true;
    case S::Home:
      out.key = Key::Home;
      return true;
    case S::End:
      out.key = Key::End;
      return true;
    case S::PageUp:
      out.key = Key::PageUp;
      return true;
    case S::PageDown:
      out.key = Key::PageDown;
      return true;
    default:
      return false;
  }
}

bool repeats(const Key key) {
  return key == Key::Left || key == Key::Right || key == Key::Up || key == Key::Down || key == Key::Backspace ||
         key == Key::Delete;
}

// The keyboard host sends one event per press, so held arrows and Backspace
// repeat here, from the press and release edges it also reports.
void readKeyboard() {
  static KeyPress last{};
  static bool held = false;
  static uint32_t nextRepeat = 0;
  const uint32_t now = millis();

  freeink::KeyEvent event;
  while (BleKbd.popKey(event)) {
    KeyPress key{};
    if (!translate(event, key)) {
      last = {};  // holding this key must not repeat the one before it
      continue;
    }
    add(key);
    last = key;
  }
  freeink::RawButtonEvent edge;
  while (BleKbd.popRawButton(edge)) {
    held = edge.pressed;
    nextRepeat = now + 450;
  }
  if (!BleKbd.isConnected()) held = false;
  if (held && repeats(last.key) && static_cast<int32_t>(now - nextRepeat) >= 0 && waiting.size() < 4) {
    add(last);
    nextRepeat = now + 60;
  }
}

// Keys typed in a serial monitor work too, to try the app without a keyboard.
void readSerial() {
  static int escape = 0;
  static uint32_t escapeAt = 0;
  while (Serial.available() > 0) {
    const int c = Serial.read();
    if (escape == 1 && c == '[') {
      escape = 2;
    } else if (escape == 2) {
      escape = 0;
      if (c == 'A') add({Key::Up});
      if (c == 'B') add({Key::Down});
      if (c == 'C') add({Key::Right});
      if (c == 'D') add({Key::Left});
    } else if (c == 27) {
      escape = 1;
      escapeAt = millis();
    } else if (c == '\r') {
      add({Key::Enter});
    } else if (c == '\t') {
      add({Key::Tab});
    } else if (c == 8 || c == 127) {
      add({Key::Backspace});
    } else if (c > 0 && c < 27 && c != '\n') {
      add({Key::Char, static_cast<char>('a' + c - 1), true});
    } else if (c >= ' ' && c < 127) {
      add({Key::Char, static_cast<char>(c)});
    }
  }
  if (escape == 1 && millis() - escapeAt > 50) {  // no arrow follows: the Esc key itself
    escape = 0;
    add({Key::Escape});
  }
}

void readInput() {
  readButtons();
  readWheel();
  readKeyboard();
  readSerial();
}

// --- Screen --------------------------------------------------------------------

// The panel driver waits here during a refresh, so typing goes on.
void whileBusy(const void*) {
  readInput();
  delay(1);
}

void show(const bool clean) {
  if (!clean && memcmp(shown, canvas.data(), sizeof(shown)) == 0) return;
  memcpy(shown, canvas.data(), sizeof(shown));
  static uint8_t picture[sizeof(shown)];
  if (T002_FLIP) {
    for (size_t i = 0; i < sizeof(shown); ++i) {
      uint8_t b = shown[sizeof(shown) - 1 - i];
      b = static_cast<uint8_t>((b & 0xF0) >> 4 | (b & 0x0F) << 4);
      b = static_cast<uint8_t>((b & 0xCC) >> 2 | (b & 0x33) << 2);
      picture[i] = static_cast<uint8_t>((b & 0xAA) >> 1 | (b & 0x55) << 1);
    }
  } else {
    memcpy(picture, shown, sizeof(shown));
  }
  if (clean) {
    panel.writeImageForFullRefresh(picture, 0, 0, Canvas::W, Canvas::H);
    panel.refresh(false);
    fastRefreshes = 0;
  } else {
    panel.writeImage(picture, 0, 0, Canvas::W, Canvas::H);
    panel.refresh(true);
    panel.writeImageAgain(picture, 0, 0, Canvas::W, Canvas::H);
    ++fastRefreshes;
  }
}

void showNotice(const char* title, const char* text) {
  canvas.clear();
  canvas.text(pageFace(), 40, 90, title);
  canvas.text(uiFace(), 40, 130, text);
}

// --- Keyboard pairing ----------------------------------------------------------

bool wasScanning = false;
bool choosing = false;  // the list of keyboards is open

// Looking for keyboards drops the paired one, so take it back when none is chosen.
void reconnect() {
  if (!BleKbd.isConnected() && BleKbd.pairedCount() > 0) BleKbd.connect(BleKbd.paired(0).addr);
}

void scan() {
  if (choosing) {
    choosing = false;
    app->dismiss();
  }
  BleKbd.disconnect();
  BleKbd.startScan(SCAN_MS);
  wasScanning = true;
  app->say("Looking for keyboards... wake yours up now");
  redraw = true;
}

void offerKeyboards() {
  std::vector<std::string> names;
  std::vector<std::string> addresses;
  for (uint8_t i = 0; i < BleKbd.deviceCount(); ++i) {
    const auto& device = BleKbd.device(i);
    if (!device.hid) continue;
    names.emplace_back(device.name);
    addresses.emplace_back(device.addr);
  }
  if (names.empty()) {
    reconnect();
    app->say("No keyboard found. Hold MENU to look again");
    return;
  }
  choosing = true;
  app->ask("Which keyboard is yours?", {}, std::move(names), [addresses](const int choice) {
    choosing = false;
    BleKbd.connect(addresses[choice].c_str());
    app->say("Connecting...");
  });
}

void pumpKeyboard() {
  // While linked, poll() forgets a key held for 150 ms, and the next report would
  // type it again. It has nothing else to do then.
  if (wasScanning || !BleKbd.isConnected()) BleKbd.poll();
  if (choosing && !app->asking()) {
    choosing = false;
    reconnect();
  }
  if (wasScanning && !BleKbd.isScanning()) {
    wasScanning = false;
    offerKeyboards();
    redraw = true;
  }
  uint32_t code = 0;
  static bool codeShown = false;
  if (BleKbd.takePairingPasskey(code)) {
    char text[8];
    snprintf(text, sizeof(text), "%06u", static_cast<unsigned>(code));
    app->ask("Type this on the keyboard, then Enter", text, {"Close"}, [](int) {});
    codeShown = redraw = true;
  }
  char reason[48];
  if (BleKbd.takeConnectFailure(reason, sizeof(reason))) {
    app->say(std::string("Keyboard: ") + reason);
    redraw = true;
  }
  static bool connected = false;
  if (BleKbd.isConnected() != connected) {
    connected = !connected;
    if (connected && codeShown) app->dismiss();
    if (connected) app->say({});
    codeShown = false;
    app->setKeyboard(connected ? "" : "no keyboard");
    redraw = true;
  }
}

// --- Battery and sleep ---------------------------------------------------------

int readBattery() {
  Wire.beginTransmission(board::GAUGE_ADDRESS);
  Wire.write(0x04);  // charge, in 1/256 percent
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom(board::GAUGE_ADDRESS, 2) != 2) return -1;
  const int percent = Wire.read();
  Wire.read();
  return std::min(percent, 100);
}

void powerDown(const char* notice) {
  showNotice("Asleep", notice);
  show(true);
  panel.hibernate();
  BleKbd.end();
  uint64_t pins = 0;
  for (const int pin : {board::KEY_MENU, board::KEY_EXIT, board::KNOB_PUSH}) {
    const auto gpio = static_cast<gpio_num_t>(pin);
    rtc_gpio_pullup_en(gpio);
    rtc_gpio_pulldown_dis(gpio);
    pins |= 1ULL << pin;
  }
  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
  esp_sleep_enable_ext1_wakeup(pins, ESP_EXT1_WAKEUP_ANY_LOW);
  esp_deep_sleep_start();
}

void sleepNow() {
  if (!app->saveNow()) {  // keep the text in memory rather than lose it
    lastKeyMs = millis();
    redraw = true;
    return;
  }
  powerDown("Everything is saved. Press the knob, MENU or EXIT to wake.");
}
}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(board::PANEL_POWER, OUTPUT);
  digitalWrite(board::PANEL_POWER, HIGH);
  delay(20);
  // After deep sleep these pins still belong to the wake-up circuit.
  for (const int pin : {board::KEY_MENU, board::KEY_EXIT, board::KNOB_PUSH}) {
    rtc_gpio_deinit(static_cast<gpio_num_t>(pin));
  }
  // The wheel's push shares the serial line, so it is read without changing its pin.
  for (const auto& b : buttons) {
    if (b.pin != board::WHEEL_PUSH) pinMode(b.pin, INPUT_PULLUP);
  }
  pinMode(board::WHEEL_A, INPUT_PULLUP);
  pinMode(board::WHEEL_B, INPUT_PULLUP);
  attachInterrupt(board::WHEEL_A, onWheel, CHANGE);
  attachInterrupt(board::WHEEL_B, onWheel, CHANGE);
  Wire.begin(board::GAUGE_SDA, board::GAUGE_SCL);

  panelSpi.begin(board::PANEL_SCK, -1, board::PANEL_MOSI, -1);
  panel.selectSPI(panelSpi, SPISettings(10000000, MSBFIRST, SPI_MODE0));
  panel.init(0, true, 10, false);
  panel.setBusyCallback(whileBusy);

  while (!files.mount()) {
    showNotice("No card", "Put in a memory card (FAT32 or exFAT), then press the knob.");
    show(false);
    waiting.clear();
    while (waiting.empty()) {
      readInput();
      if (millis() - lastKeyMs > SLEEP_AFTER_MS) powerDown("Put in a memory card, then press the knob.");
      delay(5);
    }
  }
  waiting.clear();

  app = std::make_unique<WorldApp>(files, esp_random());
  app->setKeyboard("no keyboard");
  app->setBattery(readBattery());
  if (!BleKbd.begin("Terminal 002")) {
    app->say("Bluetooth did not start");
  } else if (BleKbd.pairedCount() == 0) {
    scan();
  }
  lastKeyMs = millis();
}

void loop() {
  readInput();
  pumpKeyboard();
  while (!waiting.empty()) {
    const KeyPress key = waiting.front();
    waiting.pop_front();
    if (key.key == SCAN) {
      scan();
    } else if (key.key == FORGET) {
      while (BleKbd.pairedCount() > 0) {
        const std::string address = BleKbd.paired(0).addr;
        const uint8_t before = BleKbd.pairedCount();
        BleKbd.forget(address.c_str());
        if (BleKbd.pairedCount() == before) break;
      }
      app->say("Keyboards forgotten. Hold MENU to add one");
    } else {
      app->press(key, millis());
    }
    redraw = true;
  }
  if (app->tick(millis())) redraw = true;

  static uint32_t lastBattery = 0;
  if (millis() - lastBattery > 60000) {
    lastBattery = millis();
    app->setBattery(readBattery());
    redraw = true;
  }

  if (redraw) {
    redraw = false;
    app->draw(canvas);
    const bool changed = app->takeScreenChanged();
    show(changed && fastRefreshes >= CLEAN_ON_CHANGE);
  } else if (fastRefreshes >= CLEAN_IN_PAUSE && millis() - lastKeyMs > PAUSE_MS) {
    show(true);
  }
  if (millis() - lastKeyMs > SLEEP_AFTER_MS) sleepNow();
  delay(2);
}
