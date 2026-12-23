#pragma once

#include <SPI.h>
#include <WorldStore.h>

// World files on the CrowPanel's card slot (FAT32 or exFAT).
class CardFiles final : public world::Files {
 public:
  // Only needed for the first try: every call here mounts a card that was put back.
  bool mount();

  void list(const std::string& dir, bool folders, std::vector<std::string>& out) override;
  bool exists(const std::string& path) override;
  bool read(const std::string& path, size_t cap, std::string& out) override;
  size_t size(const std::string& path) override;
  bool write(const std::string& path, const std::string& text) override;
  bool makeDir(const std::string& path) override;
  bool move(const std::string& from, const std::string& to) override;

 private:
  // False when there is no card. Mounts one that was taken out and put back.
  bool ready();
  SPIClass spi{HSPI};
  bool started = false;
  bool mounted = false;
  uint32_t triedAt = 0;
};
