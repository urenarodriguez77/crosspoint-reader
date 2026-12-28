#include "MossInboxActivity.h"

#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>

#include "MappedInputManager.h"
#include "MossDumpActivity.h"
#include "MossInbox.h"
#include "MossPopup.h"
#include "MossTaskStore.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

namespace {
constexpr uint8_t CTRL_MASK = 0x11;  // left or right Ctrl in HID modifier bits
}  // namespace

MossInboxActivity::MossInboxActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("MossInbox", renderer, mappedInput) {}

void MossInboxActivity::onEnter() {
  UiListActivity::onEnter();
  reload();
  nav.selected = items.empty() ? 0 : 1;
}

void MossInboxActivity::onExit() {
  menu.dismiss();
  UiListActivity::onExit();
}

void MossInboxActivity::reload() {
  MossInbox::load(items);
  rowItems.clear();
  rowItems.reserve(items.size() + 1);
  fui::ListItem add;
  add.label = "+ Add thoughts";
  add.subtitle = message.empty() ? "Type fast, sort later" : message.c_str();
  add.bold = true;
  rowItems.push_back(add);
  for (size_t i = 0; i < items.size(); ++i) {
    fui::ListItem item;
    item.label = items[i].c_str();
    item.actionValue = static_cast<int16_t>(i + 1);
    if (i == 0) item.sectionHeading = "To sort";
    rowItems.push_back(item);
  }
  if (items.empty()) {
    snprintf(headerText, sizeof(headerText), "Brain dump");
  } else {
    snprintf(headerText, sizeof(headerText), "Brain dump  %d to sort", static_cast<int>(items.size()));
  }
  if (nav.selected >= listCount()) nav.selected = listCount() - 1;
  requestUpdate();
}

void MossInboxActivity::openDump(std::string initial) {
  app.clearTapFlash();
  if (!bleturner::status().connected) {
    // No keyboard: one thought at a time with the on-screen keyboard.
    auto editor = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "New thought", std::move(initial),
                                                           MossInbox::MAX_TEXT, InputType::Text);
    if (!editor) return;
    startActivityForResult(std::move(editor), [this](const ActivityResult& result) {
      if (!result.isCancelled) MossInbox::append(std::get<KeyboardResult>(result.data).text);
      reload();
    });
    return;
  }
  auto dump = makeUniqueNoThrow<MossDumpActivity>(renderer, mappedInput, std::move(initial));
  if (!dump) {
    LOG_ERR("MOSS", "OOM: dump");
    return;
  }
  startActivityForResult(std::move(dump), [this](const ActivityResult&) { reload(); });
}

void MossInboxActivity::toTasks(const int item, const bool toTop) {
  if (item < 0 || item >= static_cast<int>(items.size())) return;
  if (!MossTaskStore::addTask(items[item], toTop)) {
    message = "Could not add it. The task list may be full.";
    reload();
    return;
  }
  message = toTop ? "Added to your Top 3." : "Added to your tasks.";
  items.erase(items.begin() + item);
  MossInbox::save(items);
  reload();
}

void MossInboxActivity::remove(const int item) {
  if (item < 0 || item >= static_cast<int>(items.size())) return;
  items.erase(items.begin() + item);
  MossInbox::save(items);
  message = "Deleted.";
  reload();
}

void MossInboxActivity::edit(const int item) {
  if (item < 0 || item >= static_cast<int>(items.size())) return;
  auto editor = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "Edit thought", items[item],
                                                         MossInbox::MAX_TEXT, InputType::Text);
  if (!editor) return;
  app.clearTapFlash();
  startActivityForResult(std::move(editor), [this, item](const ActivityResult& result) {
    if (!result.isCancelled && item < static_cast<int>(items.size())) {
      const auto& text = std::get<KeyboardResult>(result.data).text;
      if (text.empty()) {
        items.erase(items.begin() + item);
      } else {
        items[item] = text;
      }
      MossInbox::save(items);
    }
    reload();
  });
}

void MossInboxActivity::openMenu(const int item) {
  const char* options[] = {"Add to tasks", "Add to Top 3", "Edit", "Delete"};
  app.clearTapFlash();
  menu.show("Thought", items[item].c_str(), options, 4, 0, [this, item](const int choice) {
    if (choice == 0) toTasks(item, false);
    if (choice == 1) toTasks(item, true);
    if (choice == 2) edit(item);
    if (choice == 3) remove(item);
  });
  requestUpdate();
}

void MossInboxActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  nav.selected = index;
  if (index == 0) {
    openDump();
  } else {
    openMenu(index - 1);
  }
}

bool MossInboxActivity::handleCustomInput() {
  if (MossPopup::input(menu, mappedInput, [this] { requestUpdate(); })) return true;
  bleturner::TypedKey key;
  while (bleturner::popTypedKey(key)) {
    using S = bleturner::TypedSpecial;
    const int item = nav.selected - 1;
    if (key.mods & CTRL_MASK) {
      if (key.ch == 't') toTasks(item, false);
      if (key.ch == 'p') toTasks(item, true);
      continue;
    }
    if (key.special == S::Escape) {
      finish();
      return true;
    }
    if (key.ch != 0 && key.ch != ' ') {
      openDump(std::string(1, key.ch));
      return true;
    }
    const int count = listCount();
    if (key.special == S::Up) {
      moveSelectionTo((nav.selected + count - 1) % count);
    } else if (key.special == S::Down) {
      moveSelectionTo((nav.selected + 1) % count);
    } else if (key.special == S::Enter || key.ch == ' ') {
      activateIndex(nav.selected);
      return true;
    } else if (key.special == S::Delete || key.special == S::Backspace) {
      remove(item);
    }
  }
  return false;
}

void MossInboxActivity::render(RenderLock&& lock) {
  if (menu.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

void MossInboxActivity::buildScreen(UiScreen& screen) {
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
