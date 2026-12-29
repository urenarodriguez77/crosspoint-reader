#include "MossTheme.h"

#if FREEINK_CAP_TOUCH

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <string>
#include <vector>

#include "MossMenuIcons.h"
#include "MossSlab.h"
#include "RecentBooksStore.h"

namespace {
static_assert(MossMetrics::values.homeTopPadding == MossSlab::BAR_H);

const freeink::Icon* menuIcon(const UIIcon icon) {
  switch (icon) {
    case UIIcon::Blocks:  // the home menu uses it for the Moss planner only
      return &icon_menu_moss_32;
    case UIIcon::Folder:
      return &icon_menu_folder_32;
    case UIIcon::Library:
      return &icon_menu_library_32;
    case UIIcon::Plugins:
      return &icon_menu_plugins_32;
    case UIIcon::Book:
      return &icon_menu_book_32;
    case UIIcon::Transfer:
      return &icon_menu_transfer_32;
    case UIIcon::Settings:
      return &icon_menu_settings_32;
    default:
      return nullptr;
  }
}

// Capitals suit the small bar, but only plain ASCII can be raised here.
std::string barTitle(std::string text) {
  if (std::any_of(text.begin(), text.end(), [](const char c) { return static_cast<unsigned char>(c) >= 0x80; })) {
    return text;
  }
  std::transform(text.begin(), text.end(), text.begin(),
                 [](const char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; });
  return text;
}
}  // namespace

void MossTheme::drawHeader(const GfxRenderer& renderer, const Rect rect, const char* title, const char* subtitle,
                           const bool backButton) const {
  if (title || backButton) {
    BaseTheme::drawHeader(renderer, rect, title, subtitle, backButton);
    return;
  }
  // Only the home screen has neither a title nor a way back.
  MossSlab::drawBar(renderer, barTitle(tr(STR_CONTINUE_READING)).c_str(), "", false);
}

void MossTheme::drawRecentBookCover(GfxRenderer& renderer, const Rect rect, const std::vector<RecentBook>& recentBooks,
                                    const int selectorIndex, bool&, bool&, bool&, std::function<bool()>,
                                    const int progress) const {
  const bool open = !recentBooks.empty();
  MossSlab::drawBook(renderer, {rect.x, rect.y, rect.width, rect.height},
                     open ? recentBooks.front().title.c_str() : tr(STR_NO_OPEN_BOOK), open ? progress : -1,
                     open && selectorIndex == 0);
}

int MossTheme::getMenuRowHeight(const GfxRenderer& renderer, const int rowCount) const {
  constexpr auto& m = MossMetrics::values;
  const int height = renderer.getScreenHeight() - m.homeTopPadding - m.homeCoverTileHeight - m.homeMenuTopOffset;
  return std::clamp(height / std::max(1, rowCount), 56, 98);
}

void MossTheme::drawButtonMenu(GfxRenderer& renderer, const Rect rect, const int buttonCount, const int selectedIndex,
                               const std::function<std::string(int index)>& buttonLabel,
                               const std::function<UIIcon(int index)>& rowIcon) const {
  const int height = getMenuRowHeight(renderer, buttonCount);
  for (int i = 0; i < buttonCount; ++i) {
    // No rule next to the black selected row.
    const bool rule = i + 1 < buttonCount && i != selectedIndex && i + 1 != selectedIndex;
    MossSlab::drawMenuRow(renderer, {rect.x, rect.y + i * height, rect.width, height}, buttonLabel(i).c_str(),
                          menuIcon(rowIcon(i)), i == selectedIndex, rule);
  }
}

#endif  // FREEINK_CAP_TOUCH
