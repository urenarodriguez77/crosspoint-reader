// Battery gauge (MAX17048) and card wiring.

#include <BoardConfig.h>
#include <HalPowerManager.h>
#include <Wire.h>

#include <algorithm>

#include "Board.h"
#include "DeckHal.h"

HalPowerManager powerManager;

bool HalPowerManager::readBatteryPercentage(uint16_t& percent) const {
  Wire.beginTransmission(board::GAUGE_ADDRESS);
  Wire.write(0x04);  // charge, in 1/256 percent
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(board::GAUGE_ADDRESS, 2) != 2) return false;
  percent = static_cast<uint16_t>(std::min(Wire.read(), 100));
  Wire.read();
  return true;
}

uint16_t HalPowerManager::getBatteryPercentage() const {
  constexpr unsigned long POLL_MS = 30000;
  if (_batteryLastPollMs == 0 || millis() - _batteryLastPollMs >= POLL_MS) {
    uint16_t percent = 0;
    if (readBatteryPercentage(percent)) _batteryCachedPercent = percent;
    _batteryLastPollMs = std::max(millis(), 1UL);
  }
  return static_cast<uint16_t>(_batteryCachedPercent);
}

// The keyboard's radio needs full speed, so the deck does not slow down between keys.
void HalPowerManager::setPowerSaving(bool) {}
HalPowerManager::Lock::Lock() = default;
HalPowerManager::Lock::~Lock() = default;

void deck::setUpBoard() {
  auto& active = BoardConfig::ACTIVE;
  constexpr int8_t NONE = BoardConfig::PIN_UNASSIGNED;
  active.name = "t002";
  active.inputStyle = BoardConfig::InputStyle::DigitalButtons;
  active.displayWidth = 792;
  active.displayHeight = 272;
  active.sd = {board::CARD_SCK, board::CARD_MISO, board::CARD_MOSI, board::CARD_CS, board::CARD_POWER, true, 20000000};
  active.input = {NONE, NONE, NONE, NONE, NONE, NONE, NONE, false};
  active.batteryAdc = NONE;
  active.sensors = {NONE, NONE, 0, 0, 0, 0, 0, BoardConfig::RtcType::None, BoardConfig::ImuType::None};
  active.power = {};
}
