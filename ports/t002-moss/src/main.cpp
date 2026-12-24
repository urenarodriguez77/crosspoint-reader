// Moss as the whole firmware of the Terminal 002 writer deck. The screens are the ones the X4 runs,
// compiled from src/activities; this folder holds only what the deck's hardware needs.

#include <Arduino.h>
#include <BleKeyboardHost.h>
#include <BlePageTurner.h>
#include <BoardConfig.h>
#include <FontDecompressor.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <HalGPIO.h>
#include <HalMemory.h>
#include <HalStorage.h>
#include <HalSystem.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <TrustedTime.h>
#include <WiFi.h>
#include <builtinFonts/all.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "DeckHal.h"
#include "DeckMenuActivity.h"
#include "FontCacheManager.h"
#include "MappedInputManager.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"
#include "activities/planner/MossOrientation.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/ButtonNavigator.h"
#include "util/Timezones.h"

SET_LOOP_TASK_STACK_SIZE(24 * 1024)

GfxRenderer renderer(display);
MappedInputManager mappedInputManager(gpio, renderer);
ActivityManager activityManager(renderer, mappedInputManager);
FontDecompressor fontDecompressor;
FontCacheManager fontCacheManager(renderer.getFontMap(), renderer.getSdCardFonts(), renderer.getTtfFonts());

namespace {
constexpr uint32_t SLEEP_AFTER_MS = 15 * 60 * 1000;
constexpr uint32_t CLEAN_AFTER_MS = 3000;  // a pause long enough for a slow refresh
uint32_t lastInputMs = 0;

EpdFont small(&ubuntu_8_regular);
EpdFont ui10(&ubuntu_10_regular), ui10Bold(&ubuntu_10_bold);
EpdFont ui12(&ubuntu_12_regular), ui12Bold(&ubuntu_12_bold);
EpdFont sans14(&notosans_14_regular), sans14Bold(&notosans_14_bold), sans14Italic(&notosans_14_italic),
    sans14BoldItalic(&notosans_14_bolditalic);
EpdFont sans16(&notosans_16_regular), sans16Bold(&notosans_16_bold), sans16Italic(&notosans_16_italic),
    sans16BoldItalic(&notosans_16_bolditalic);
EpdFont sans18(&notosans_18_regular), sans18Bold(&notosans_18_bold), sans18Italic(&notosans_18_italic),
    sans18BoldItalic(&notosans_18_bolditalic);

void addFonts() {
  if (!fontDecompressor.init()) LOG_ERR("MAIN", "Font decompressor init failed");
  fontCacheManager.setFontDecompressor(&fontDecompressor);
  renderer.setFontCacheManager(&fontCacheManager);
  renderer.insertFont(SMALL_FONT_ID, EpdFontFamily(8, &small));
  renderer.insertFont(UI_10_FONT_ID, EpdFontFamily(10, &ui10, &ui10Bold));
  renderer.insertFont(UI_12_FONT_ID, EpdFontFamily(12, &ui12, &ui12Bold));
  renderer.insertFont(NOTOSANS_14_FONT_ID, EpdFontFamily(14, &sans14, &sans14Bold, &sans14Italic, &sans14BoldItalic));
  renderer.insertFont(NOTOSANS_16_FONT_ID, EpdFontFamily(16, &sans16, &sans16Bold, &sans16Italic, &sans16BoldItalic));
  renderer.insertFont(NOTOSANS_18_FONT_ID, EpdFontFamily(18, &sans18, &sans18Bold, &sans18Italic, &sans18BoldItalic));
}

void showNotice(const char* title, const char* text) {
  RenderLock lock;
  renderer.clearScreen();
  renderer.drawText(NOTOSANS_18_FONT_ID, 40, 80, title, true, EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, 40, 130, text);
  renderer.displayBuffer();
}

// Returns only when a page cannot be saved: sleep would lose its text.
void sleepNow(const char* text) {
  activityManager.prepareForSleep();
  if (activityManager.hasUnsavedText()) {
    lastInputMs = millis();
    // Back to the page, which says NOT SAVED.
    if (DeckMenuActivity::isOpen()) deck::press(HalGPIO::BTN_BACK);
    activityManager.requestUpdate();
    return;
  }
  activityManager.goToSleep();
  trustedtime::note();
  bleturner::beforeSleep(2000);
  WiFi.mode(WIFI_OFF);
  showNotice("Asleep", text);
  {
    RenderLock lock;
    deck::parkPanel();
  }
  Storage.prepareForDeepSleep();
  deck::deepSleep();
}

void waitForCard() {
  while (!Storage.begin()) {
    showNotice("No card", "Put in a memory card (FAT32 or exFAT), then press the knob.");
    const uint32_t start = millis();
    do {
      if (millis() - start > SLEEP_AFTER_MS) sleepNow("Put in a memory card, then press the knob.");
      delay(5);
      gpio.update();
    } while (!gpio.wasReleased(HalGPIO::BTN_CONFIRM));
  }
}

// --- Keyboard ------------------------------------------------------------------

namespace radio {
bleturner::Heap heap() {
  const auto h = HalMemory::getInternalHeap();
  return {h.freeBytes, h.largestBlockBytes};
}
bool ready() { return true; }
bool never() { return false; }
bool ignore(bleturner::Action) { return false; }
void nothing() {}
void holdFullSpeed(bool) {}
void log(const bool error, const char* format, va_list args) {
  if (!error && LOG_LEVEL < 1) return;
  char line[160];
  vsnprintf(line, sizeof(line), format, args);
  logPrintf(error ? "ERR" : "INF", "BLE", "%s", line);
}
const bleturner::Host host{heap, ready, ignore, ready, never, nothing, holdFullSpeed, log, nullptr};
}  // namespace radio

// A keyboard that asks for a code gets it on the screen, over whatever is there.
void showPairingCode() {
  uint32_t code = 0;
  if (!BleKbd.takePairingPasskey(code)) return;
  char text[64];
  snprintf(text, sizeof(text), "Type %06u on the keyboard, then Enter.", static_cast<unsigned>(code));
  showNotice("Pairing", text);
}

// Screens from the reader's settings know only buttons, so typed arrows, Enter and Esc press them.
void typeAsButtons() {
  bleturner::TypedKey key;
  while (bleturner::popTypedKey(key)) {
    using S = bleturner::TypedSpecial;
    if (key.special == S::Up) deck::press(HalGPIO::BTN_UP);
    if (key.special == S::Down) deck::press(HalGPIO::BTN_DOWN);
    if (key.special == S::Left) deck::press(HalGPIO::BTN_LEFT);
    if (key.special == S::Right) deck::press(HalGPIO::BTN_RIGHT);
    if (key.special == S::Enter) deck::press(HalGPIO::BTN_CONFIRM);
    if (key.special == S::Escape) deck::press(HalGPIO::BTN_BACK);
  }
}

void tickRadio() {
  bleturner::Scene scene{};
  scene.where = DeckMenuActivity::isPairing() ? bleturner::Where::Elsewhere : bleturner::Where::TextEntry;
  scene.visit = activityManager.visit();
  scene.pageShown = true;
  scene.localKey = gpio.wasAnyReleased();
  scene.keyboard = true;
  if (bleturner::tick(scene)) lastInputMs = millis();
  showPairingCode();

  // Keys pressed on the pairing screen must not act on the next one.
  static bool wasPairing = false;
  if (wasPairing && !DeckMenuActivity::isPairing()) {
    bleturner::TypedKey key;
    while (bleturner::popTypedKey(key)) {
    }
  }
  wasPairing = DeckMenuActivity::isPairing();

  const auto status = bleturner::status();
  // With no keyboard for a while the radio stops. Any button brings it back.
  if (status.idleStopped && gpio.wasAnyPressed()) bleturner::switchOn();
  // A keyboard hides or brings back the on-screen keys, and ends a pairing code.
  static bool linked = false;
  if (status.connected != linked) {
    linked = status.connected;
    activityManager.requestUpdate();
  }
}
}  // namespace

void setup() {
  deck::setUpBoard();
  Serial.begin(115200);
  HalSystem::begin();
  gpio.begin();
  display.begin();
  renderer.begin();
  renderer.setOrientation(GfxRenderer::Orientation::LandscapeCounterClockwise);
  addFonts();
  waitForCard();
  HalSystem::checkPanic();

  // What a fresh card starts with; a saved settings file wins.
  SETTINGS.orientation = CrossPointSettings::ORIENTATION::LANDSCAPE_CCW;
  SETTINGS.ble.enabled = 1;
  SETTINGS.loadFromFile();
  timezones::applyToClock();
  I18N.setLanguage(static_cast<Language>(SETTINGS.language));
  UITheme::getInstance().reload();
  ButtonNavigator::setMappedInputManager(mappedInputManager);
  trustedtime::init();
  bleturner::begin(radio::host, SETTINGS.ble);

  activityManager.begin();
  activityManager.goHome();
  if (SETTINGS.ble.peerAddr[0] == '\0') {
    activityManager.pushActivity(std::make_unique<DeckMenuActivity>(renderer, mappedInputManager, true));
  }
  lastInputMs = millis();
}

void loop() {
  mappedInputManager.update();
  tickRadio();
  if (gpio.wasAnyPressed() || activityManager.preventAutoSleep()) lastInputMs = millis();
  if (!activityManager.isForegroundTextEntry()) typeAsButtons();

  switch (deck::takeMenuKey()) {
    case deck::MenuKey::Pressed:
      lastInputMs = millis();
      if (DeckMenuActivity::isOpen()) {
        deck::press(HalGPIO::BTN_BACK);
      } else {
        activityManager.pushActivity(std::make_unique<DeckMenuActivity>(renderer, mappedInputManager));
      }
      break;
    case deck::MenuKey::Held:
      sleepNow("Press the knob, MENU or EXIT to wake.");
      break;
    case deck::MenuKey::None:
      activityManager.loop();
      break;
  }
  const uint32_t now = millis();
  const uint32_t idleMs = std::min(now - lastInputMs, now - std::min(now, deck::lastPaintMs()));
  if (DeckMenuActivity::takeSleepRequest() || idleMs > SLEEP_AFTER_MS) {
    sleepNow("Press the knob, MENU or EXIT to wake.");
  }
  if (idleMs > CLEAN_AFTER_MS) {
    RenderLock lock(RenderLock::Mode::Try);
    if (lock.ownsLock()) deck::cleanPanelIfNeeded();
  }
  delay(2);
}
