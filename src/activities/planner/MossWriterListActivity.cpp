#include "MossWriterListActivity.h"

#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include "MossWriterActivity.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

MossWriterListActivity::MossWriterListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("MossWriterList", renderer, mappedInput) {}

void MossWriterListActivity::onEnter() {
  UiListActivity::onEnter();
  reload();
  nav.selected = 0;
}

void MossWriterListActivity::reload() {
  MossPages::list(pages);
  rowItems.clear();
  rowItems.reserve(pages.size() + 1);
  fui::ListItem add;
  add.label = "+ New page";
  add.bold = true;
  add.actionValue = 0;
  rowItems.push_back(add);
  for (size_t i = 0; i < pages.size(); ++i) {
    fui::ListItem item;
    item.label = pages[i].title.c_str();
    item.actionValue = static_cast<int16_t>(i + 1);
    rowItems.push_back(item);
  }
  if (nav.selected >= listCount()) nav.selected = listCount() - 1;
  requestUpdate();
}

void MossWriterListActivity::openPage(const std::string& path) {
  if (path.empty()) return;
  auto writer = makeUniqueNoThrow<MossWriterActivity>(renderer, mappedInput, path);
  if (!writer) {
    LOG_ERR("MOSS", "OOM: writer");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(writer), [this](const ActivityResult&) { reload(); });
}

void MossWriterListActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  nav.selected = index;
  openPage(index == 0 ? MossPages::nextPath() : pages[index - 1].path);
}

bool MossWriterListActivity::handleCustomInput() {
  bleturner::TypedKey key;
  while (bleturner::popTypedKey(key)) {
    using S = bleturner::TypedSpecial;
    const int count = listCount();
    if (key.special == S::Up) {
      moveSelectionTo((nav.selected + count - 1) % count);
      requestUpdate();
    } else if (key.special == S::Down) {
      moveSelectionTo((nav.selected + 1) % count);
      requestUpdate();
    } else if (key.special == S::Enter) {
      activateIndex(nav.selected);
      return true;
    } else if (key.special == S::Escape) {
      finish();
      return true;
    }
  }
  return false;
}

void MossWriterListActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
                  static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
                  static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height) + metrics.buttonHintsHeight),
                  static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = rowItems.data();
  props.count = static_cast<uint16_t>(rowItems.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  syncListViewport(screen, props);
  screen.list(props);
}
