#include "MossWorldListActivity.h"

#include <BlePageTurner.h>
#include <Logging.h>
#include <Memory.h>

#include <utility>

#include "MossPopup.h"
#include "MossWorldActivity.h"
#include "MossWorldKit.h"
#include "activities/RenderLock.h"
#include "activities/util/KeyboardEntryActivity.h"

namespace fui = freeink::ui;

MossWorldListActivity::MossWorldListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("MossWorldList", renderer, mappedInput, /*wantsTouchLongPress=*/true) {}

void MossWorldListActivity::onEnter() {
  UiListActivity::onEnter();
  reload();
  nav.selected = worlds.empty() ? 0 : 1;
}

void MossWorldListActivity::onExit() {
  menu.dismiss();
  UiListActivity::onExit();
}

void MossWorldListActivity::reload(const std::string& select) {
  auto found = MossWorldKit::store().worlds();
  RenderLock lock(*this);
  worlds = std::move(found);
  message = std::exchange(nextMessage, {});
  rowItems.clear();
  rowItems.reserve(worlds.size() + 1);
  fui::ListItem add;
  add.label = "+ New world";
  add.subtitle = message.empty() ? "People, places, a map and what ties them together" : message.c_str();
  add.bold = true;
  rowItems.push_back(add);
  for (size_t i = 0; i < worlds.size(); ++i) {
    fui::ListItem item;
    item.label = worlds[i].c_str();
    item.actionValue = static_cast<int16_t>(i + 1);
    rowItems.push_back(item);
    if (worlds[i] == select) nav.selected = static_cast<int>(i + 1);
  }
  if (nav.selected >= listCount()) nav.selected = listCount() - 1;
  lock.unlock();
  requestUpdate();
}

void MossWorldListActivity::openWorld(const std::string& name) {
  auto next = makeUniqueNoThrow<MossWorldActivity>(renderer, mappedInput, name);
  if (!next) {
    LOG_ERR("WORLD", "OOM: world screen");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(next), [this](const ActivityResult&) { reload(); });
}

void MossWorldListActivity::askName(std::string initial) {
  auto editor = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "Name your world", std::move(initial),
                                                         world::MAX_NAME, InputType::Text);
  if (!editor) return;
  app.clearTapFlash();
  startActivityForResult(std::move(editor), [this](const ActivityResult& result) {
    if (result.isCancelled) return;
    std::string name;
    const auto made = MossWorldKit::store().createWorld(std::get<KeyboardResult>(result.data).text, name);
    nextMessage = world::messageFor(made);
    reload(name);
    if (made == world::Result::Ok) askGenre(name, true);
  });
}

void MossWorldListActivity::askRename(const std::string& name) {
  auto editor = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "Rename world", name, world::MAX_NAME,
                                                         InputType::Text);
  if (!editor) return;
  startActivityForResult(std::move(editor), [this, name](const ActivityResult& result) {
    if (result.isCancelled) return;
    const auto& text = std::get<KeyboardResult>(result.data).text;
    nextMessage = world::messageFor(MossWorldKit::store().renameWorld(name, text));
    reload(world::safeName(text));
  });
}

void MossWorldListActivity::askGenre(const std::string& name, const bool thenOpen) {
  const char* options[] = {world::genreName(world::Genre::Fantasy), world::genreName(world::Genre::SciFi)};
  const int now = static_cast<int>(MossWorldKit::store().genre(name));
  menu.show("What kind of world?", "Sets the names, the questions and the first map. You can change it later.", options,
            world::GENRE_COUNT, now, [this, name, thenOpen](const int choice) {
              if (!MossWorldKit::store().setGenre(name, static_cast<world::Genre>(choice))) {
                nextMessage = world::messageFor(world::Result::IoError);
                reload(name);
              } else if (thenOpen) {
                openWorld(name);
              }
            });
  requestUpdate();
}

void MossWorldListActivity::openMenu(const std::string& name) {
  const char* options[] = {"Open", "Rename", "Fantasy or science fiction", "Move to trash"};
  app.clearTapFlash();
  menu.show("World", name.c_str(), options, 4, 0, [this, name](const int choice) {
    if (choice == 0) openWorld(name);
    if (choice == 1) askRename(name);
    if (choice == 2) askGenre(name, false);
    if (choice == 3) {
      nextMessage = world::messageFor(MossWorldKit::store().trashWorld(name));
      reload();
    }
  });
  requestUpdate();
}

void MossWorldListActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  nav.selected = index;
  if (index == 0) {
    askName({});
  } else {
    openWorld(worlds[index - 1]);
  }
}

void MossWorldListActivity::onRowLongPress(const int index) {
  if (index < 1 || index >= listCount()) return;
  nav.selected = index;
  openMenu(worlds[index - 1]);
}

bool MossWorldListActivity::handleCustomInput() {
  if (MossPopup::input(menu, mappedInput, [this] { requestUpdate(); })) return true;
  bleturner::TypedKey key;
  while (bleturner::popTypedKey(key)) {
    using S = bleturner::TypedSpecial;
    const int count = listCount();
    if (key.special == S::Escape) {
      finish();
      return true;
    }
    if (key.special == S::Up) {
      moveSelectionTo((nav.selected + count - 1) % count);
    } else if (key.special == S::Down) {
      moveSelectionTo((nav.selected + 1) % count);
    } else if (key.special == S::Right) {
      onRowLongPress(nav.selected);
      return true;
    } else if (key.special == S::Enter) {
      activateIndex(nav.selected);
      return true;
    } else if (key.special == S::Delete) {
      onRowLongPress(nav.selected);
      return true;
    } else if (key.ch > ' ') {
      askName(std::string(1, key.ch));
      return true;
    }
  }
  return false;
}

void MossWorldListActivity::render(RenderLock&& lock) {
  if (menu.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

void MossWorldListActivity::buildScreen(UiScreen& screen) {
  MossWorldKit::setListMargins(renderer, screen);
  fui::ListProps props;
  props.items = rowItems.data();
  props.count = static_cast<uint16_t>(rowItems.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch | fui::InputLongPress;
  syncListViewport(screen, props);
  screen.list(props);
}
