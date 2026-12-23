#include "MossWorldKit.h"

#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <esp_random.h>

#include <algorithm>

#include "MossPages.h"
#include "components/OptionPopup.h"
#include "components/UITheme.h"

static_assert(world::MAX_PAGE == MossPages::MAX_BYTES, "the writer and the store must accept the same pages");

void MossWorldFiles::list(const std::string& dir, const bool folders, std::vector<std::string>& out) {
  HalFile root = Storage.open(dir.c_str());
  if (!root || !root.isDirectory()) return;
  char name[128];
  for (auto file = root.openNextFile(); file; file = root.openNextFile()) {
    if (file.isDirectory() != folders) continue;
    name[0] = '\0';
    file.getName(name, sizeof(name));
    if (name[0] != '\0') out.emplace_back(name);
  }
  root.close();
}

bool MossWorldFiles::exists(const std::string& path) { return Storage.exists(path.c_str()); }

size_t MossWorldFiles::size(const std::string& path) {
  HalFile file;
  if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("WORLD", path, file)) return 0;
  const size_t bytes = file.fileSize();
  file.close();
  return bytes;
}

bool MossWorldFiles::read(const std::string& path, const size_t cap, std::string& out) {
  out.clear();
  HalFile file;
  if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("WORLD", path, file)) return false;
  const size_t wanted = std::min(cap, file.fileSize());
  out.resize(wanted);
  size_t done = 0;
  while (done < wanted) {
    const int n = file.read(&out[done], wanted - done);
    if (n <= 0) break;
    done += static_cast<size_t>(n);
  }
  file.close();
  if (done == wanted) return true;
  LOG_ERR("WORLD", "Short read: %s", path.c_str());
  out.clear();
  return false;
}

bool MossWorldFiles::write(const std::string& path, const std::string& text) {
  if (Storage.writeFile(path.c_str(), String(text.c_str()))) return true;
  LOG_ERR("WORLD", "Could not write %s", path.c_str());
  return false;
}

bool MossWorldFiles::makeDir(const std::string& path) { return Storage.ensureDirectoryExists(path.c_str()); }

bool MossWorldFiles::move(const std::string& from, const std::string& to) {
  if (Storage.rename(from.c_str(), to.c_str())) return true;
  LOG_ERR("WORLD", "Could not move %s", from.c_str());
  return false;
}

void MossWorldInk::fill(const int x, const int y, const int w, const int h, const bool black) {
  if (w > 0 && h > 0) renderer.fillRect(x, y, w, h, black);
}

world::Store& MossWorldKit::store() {
  static MossWorldFiles files;
  static world::Store instance(files);
  return instance;
}

world::Random& MossWorldKit::random() {
  static world::Random instance(esp_random());
  return instance;
}

bool MossWorldKit::popupInput(OptionPopup& popup, MappedInputManager& input,
                              const std::function<void()>& requestUpdate) {
  if (!popup.isActive()) return false;
  bleturner::TypedKey key;
  while (bleturner::popTypedKey(key)) {
    using S = bleturner::TypedSpecial;
    const bool chosen = key.special == S::Enter;
    popup.handleButtons(key.special == S::Up, key.special == S::Down, chosen, key.special == S::Escape, requestUpdate);
    // The choice may have opened another popup or screen; its keys come next time.
    if (chosen || !popup.isActive()) return true;
  }
  return popup.handleInput(input, requestUpdate);
}

void MossWorldKit::setListMargins(const GfxRenderer& renderer, UiAppHost::UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(freeink::ui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height) + metrics.buttonHintsHeight),
      static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
}
