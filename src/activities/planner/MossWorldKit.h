#pragma once

#include <HalStorage.h>
#include <WorldStore.h>

#include <functional>

#include "components/UiAppHost.h"

class GfxRenderer;
class MappedInputManager;
class OptionPopup;

// Glue between the shared world core (lib/WorldCore) and this firmware.

// World files on the SD card.
class MossWorldFiles final : public world::Files {
 public:
  void list(const std::string& dir, bool folders, std::vector<std::string>& out) override;
  bool exists(const std::string& path) override;
  bool read(const std::string& path, size_t cap, std::string& out) override;
  size_t size(const std::string& path) override;
  bool write(const std::string& path, const std::string& text) override;
  bool makeDir(const std::string& path) override;
  bool move(const std::string& from, const std::string& to) override;
};

// Draws the shared map art with the reader's renderer.
class MossWorldInk final : public world::Ink {
 public:
  explicit MossWorldInk(const GfxRenderer& renderer) : renderer(renderer) {}
  void fill(int x, int y, int w, int h, bool black) override;

 private:
  const GfxRenderer& renderer;
};

namespace MossWorldKit {
world::Store& store();
// Seeded from the hardware random number generator.
world::Random& random();
// List area under the header and above the button hints.
void setListMargins(const GfxRenderer& renderer, UiAppHost::UiScreen& screen);
// OptionPopup takes touch and buttons; this adds the Bluetooth keyboard's arrows,
// Enter and Esc. True while the popup owns the input.
bool popupInput(OptionPopup& popup, MappedInputManager& input, const std::function<void()>& requestUpdate);
}  // namespace MossWorldKit
