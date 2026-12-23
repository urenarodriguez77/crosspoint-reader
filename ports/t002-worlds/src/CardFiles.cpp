#include "CardFiles.h"

#include <Arduino.h>
#include <SdFat.h>

#include <algorithm>

#include "Board.h"

namespace {
SdFs card;
}  // namespace

bool CardFiles::mount() {
  if (!started) {
    pinMode(board::CARD_POWER, OUTPUT);
    digitalWrite(board::CARD_POWER, HIGH);
    delay(20);
    spi.begin(board::CARD_SCK, board::CARD_MISO, board::CARD_MOSI, board::CARD_CS);
    started = true;
  }
  mounted = card.begin(SdSpiConfig(board::CARD_CS, DEDICATED_SPI, SD_SCK_MHZ(20), &spi));
  triedAt = millis();
  return mounted;
}

bool CardFiles::ready() {
  // A card that lost power answers no commands until it is started again.
  constexpr uint32_t RETRY_MS = 2000;  // an empty slot takes a while to give up
  csd_t info;
  if (mounted && card.card() && card.card()->readCSD(&info)) return true;
  if (!mounted && millis() - triedAt < RETRY_MS) return false;
  return mount();
}

void CardFiles::list(const std::string& dir, const bool folders, std::vector<std::string>& out) {
  if (!ready()) return;
  FsFile root = card.open(dir.c_str(), O_RDONLY);
  if (!root || !root.isDirectory()) return;
  char name[256];
  for (FsFile file = root.openNextFile(); file; file = root.openNextFile()) {
    if (file.isDirectory() != folders || file.getName(name, sizeof(name)) == 0) continue;
    out.emplace_back(name);
  }
}

bool CardFiles::exists(const std::string& path) { return ready() && card.exists(path.c_str()); }

size_t CardFiles::size(const std::string& path) {
  if (!ready()) return 0;
  FsFile file = card.open(path.c_str(), O_RDONLY);
  return file ? static_cast<size_t>(file.fileSize()) : 0;
}

bool CardFiles::read(const std::string& path, const size_t cap, std::string& out) {
  out.clear();
  if (!ready()) return false;
  FsFile file = card.open(path.c_str(), O_RDONLY);
  if (!file || file.isDirectory()) return false;
  const size_t wanted = std::min(cap, static_cast<size_t>(file.fileSize()));
  out.resize(wanted);
  if (wanted > 0 && file.read(&out[0], wanted) != static_cast<int>(wanted)) {
    out.clear();
    return false;
  }
  return true;
}

bool CardFiles::write(const std::string& path, const std::string& text) {
  if (!ready()) return false;
  const std::string fresh = path + ".tmp";
  const std::string old = path + ".bak";
  if (!card.exists(path.c_str()) && card.exists(old.c_str())) card.rename(old.c_str(), path.c_str());
  FsFile file = card.open(fresh.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
  if (!file) return false;
  const bool written = file.write(text.data(), text.size()) == text.size() && file.sync();
  if (!file.close() || !written) return false;
  if (card.exists(old.c_str()) && !card.remove(old.c_str())) return false;
  const bool hadOne = card.exists(path.c_str());
  if (hadOne && !card.rename(path.c_str(), old.c_str())) return false;
  if (!card.rename(fresh.c_str(), path.c_str())) {
    if (hadOne) card.rename(old.c_str(), path.c_str());
    return false;
  }
  if (hadOne) card.remove(old.c_str());
  return true;
}

bool CardFiles::makeDir(const std::string& path) {
  return ready() && (card.exists(path.c_str()) || card.mkdir(path.c_str(), /*pFlag=*/true));
}

bool CardFiles::move(const std::string& from, const std::string& to) {
  return ready() && card.rename(from.c_str(), to.c_str());
}
