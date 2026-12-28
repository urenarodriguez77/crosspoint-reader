// HalDisplay on the CrowPanel 5.79" (792 x 272, two SSD1683 side by side, through GxEPD2).
// The SDK's EInkDisplay member is never started: it does not know this panel.

#include <GxEPD2_EPD.h>
#include <HalDisplay.h>
#include <SPI.h>
#include <esp_heap_caps.h>
#include <gdey/GxEPD2_579_GDEY0579T93.h>

#include <atomic>

#include "Board.h"
#include "DeckHal.h"

namespace {
constexpr uint16_t W = 792;
constexpr uint16_t H = 272;
constexpr uint32_t BYTES = W / 8 * H;
// A half refresh (the X4's quick clean) is a slow full one here, so it waits for this many fast ones.
constexpr int CLEAN_ON_REQUEST = 12;
constexpr int CLEAN_IN_PAUSE = 40;

GxEPD2_579_GDEY0579T93 panel(board::PANEL_CS, board::PANEL_DC, board::PANEL_RST, board::PANEL_BUSY);
SPIClass panelSpi(FSPI);
uint8_t frame[BYTES];
uint8_t* shown = nullptr;  // in PSRAM: Bluetooth needs the internal RAM
std::atomic<uint32_t> paintedMs{0};
int fastRefreshes = CLEAN_ON_REQUEST;  // the first screen is a clean one

void show(const bool clean) {
  if (!clean && memcmp(shown, frame, BYTES) == 0) return;
  if (memcmp(shown, frame, BYTES) != 0) paintedMs.store(millis());
  memcpy(shown, frame, BYTES);
  if (clean) {
    panel.writeImageForFullRefresh(shown, 0, 0, W, H);
    panel.refresh(false);
    fastRefreshes = 0;
  } else {
    panel.writeImage(shown, 0, 0, W, H);
    panel.refresh(true);
    panel.writeImageAgain(shown, 0, 0, W, H);
    ++fastRefreshes;
  }
}
}  // namespace

HalDisplay display;

HalDisplay::HalDisplay()
    : einkDisplay(board::PANEL_SCK, board::PANEL_MOSI, board::PANEL_CS, board::PANEL_DC, board::PANEL_RST,
                  board::PANEL_BUSY) {}
HalDisplay::~HalDisplay() = default;

void HalDisplay::begin(bool) {
  pinMode(board::PANEL_POWER, OUTPUT);
  digitalWrite(board::PANEL_POWER, HIGH);
  delay(20);
  memset(frame, 0xFF, BYTES);
  if (shown == nullptr) shown = static_cast<uint8_t*>(heap_caps_calloc(1, BYTES, MALLOC_CAP_SPIRAM));
  if (shown == nullptr) shown = static_cast<uint8_t*>(calloc(1, BYTES));
  assert(shown != nullptr);
  panelSpi.begin(board::PANEL_SCK, -1, board::PANEL_MOSI, -1);
  panel.selectSPI(panelSpi, SPISettings(10000000, MSBFIRST, SPI_MODE0));
  panel.init(0, true, 10, false);
  // Only the render task waits here; input goes on in the main loop.
  panel.setBusyCallback([](const void*) { delay(2); });
}

uint8_t* HalDisplay::getFrameBuffer() const { return frame; }
void HalDisplay::clearScreen(const uint8_t color) const { memset(frame, color, BYTES); }
uint16_t HalDisplay::getDisplayWidth() const { return W; }
uint16_t HalDisplay::getDisplayHeight() const { return H; }
uint16_t HalDisplay::getDisplayWidthBytes() const { return W / 8; }
uint32_t HalDisplay::getBufferSize() const { return BYTES; }

void HalDisplay::displayBuffer(const RefreshMode mode, bool) {
  show(mode == FULL_REFRESH || (mode == HALF_REFRESH && fastRefreshes >= CLEAN_ON_REQUEST));
}
void HalDisplay::displayWindow(uint16_t, uint16_t, uint16_t, uint16_t, bool) { show(false); }
void HalDisplay::displayBufferAsync(const RefreshMode mode) { displayBuffer(mode); }
void HalDisplay::waitRefreshComplete() {}
bool HalDisplay::supportsAsyncRefresh() const { return false; }
void HalDisplay::setInverted(bool) {}
bool HalDisplay::isInverted() const { return false; }

void deck::cleanPanelIfNeeded() {
  if (fastRefreshes >= CLEAN_IN_PAUSE) show(true);
}

uint32_t deck::lastPaintMs() { return paintedMs.load(); }

void deck::parkPanel() {
  show(true);
  panel.hibernate();
}
