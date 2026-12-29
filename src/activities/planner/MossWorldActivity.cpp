#include "MossWorldActivity.h"

#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <utility>

#include "MossPopup.h"
#include "MossWorldEntriesActivity.h"
#include "MossWorldKit.h"
#include "MossWorldMapActivity.h"
#include "MossWriterActivity.h"
#include "activities/RenderLock.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UIScale.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {
constexpr int PREVIEW_CELL = 7;
constexpr int PREVIEW_W = world::Map::W * PREVIEW_CELL;
constexpr int PREVIEW_H = world::Map::H * PREVIEW_CELL;
constexpr int PANEL_PAD = 12;
constexpr int ASK_Y = PREVIEW_H + 80;
constexpr int ASK_H = 56;
constexpr int PANEL_W = PREVIEW_W + 2 * PANEL_PAD;
}  // namespace

MossWorldActivity::MossWorldActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string worldName)
    : UiListActivity("MossWorld", renderer, mappedInput), worldName(std::move(worldName)) {}

void MossWorldActivity::onEnter() {
  UiListActivity::onEnter();
  app.on(ACTION_PANEL, &MossWorldActivity::panelTrampoline, this);
  reload();
}

void MossWorldActivity::onExit() {
  popup.dismiss();
  UiListActivity::onExit();
}

void MossWorldActivity::panelTrampoline(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<MossWorldActivity*>(user);
  if (event.value == ROW_MAP) self->openMap();
  if (event.value == ROW_QUESTION) self->askQuestion();
}

void MossWorldActivity::reload() {
  int counts[world::KIND_COUNT];
  MossWorldKit::store().counts(worldName, counts);
  world::Map loaded;
  const world::MapState state = MossWorldKit::store().loadMap(worldName, loaded);

  RenderLock lock(*this);
  map = std::move(loaded);
  message = std::exchange(nextMessage, {});
  mapState = state;
  total = 0;
  rowItems.clear();
  rowItems.reserve(ROWS);
  for (int k = 0; k < world::KIND_COUNT; ++k) {
    snprintf(countText[k], sizeof(countText[k]), "%d", counts[k]);
    total += counts[k];
    fui::ListItem row;
    row.label = world::folderOf(static_cast<world::Kind>(k));
    row.value = countText[k];
    row.actionValue = static_cast<int16_t>(k);
    rowItems.push_back(row);
  }
  fui::ListItem item;
  item.label = "Map";
  item.actionValue = ROW_MAP;
  rowItems.push_back(item);
  item.label = "Ask me a question";
  item.actionValue = ROW_QUESTION;
  rowItems.push_back(item);
  lock.unlock();
  requestUpdate();
}

void MossWorldActivity::openMap() {
  auto next = makeUniqueNoThrow<MossWorldMapActivity>(renderer, mappedInput, worldName);
  if (!next) {
    LOG_ERR("WORLD", "OOM: map");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(next), [this](const ActivityResult&) { reload(); });
}

void MossWorldActivity::openKind(const world::Kind kind) {
  auto next = makeUniqueNoThrow<MossWorldEntriesActivity>(renderer, mappedInput, worldName, kind);
  if (!next) {
    LOG_ERR("WORLD", "OOM: pages");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(next), [this](const ActivityResult&) { reload(); });
}

void MossWorldActivity::openPage(const world::Entry& entry) {
  auto writer = makeUniqueNoThrow<MossWriterActivity>(renderer, mappedInput,
                                                      MossWorldKit::store().pathOf(worldName, entry.kind, entry.name));
  if (!writer) {
    LOG_ERR("WORLD", "OOM: writer");
    return;
  }
  startActivityForResult(std::move(writer), [this](const ActivityResult&) { reload(); });
}

void MossWorldActivity::askQuestion() {
  auto& rng = MossWorldKit::random();
  const auto kind = static_cast<world::Kind>(rng.below(world::KIND_COUNT));
  const std::string question = world::question(kind, MossWorldKit::store().genre(worldName), rng);
  char title[40];
  snprintf(title, sizeof(title), "Think of a %s", kind == world::Kind::Lore ? "piece of lore" : world::singular(kind));
  if (kind == world::Kind::Item || kind == world::Kind::Event) {
    snprintf(title, sizeof(title), "Think of an %s", world::singular(kind));
  }
  const char* options[] = {"Answer in a new page", "Another question"};
  app.clearTapFlash();
  popup.show(title, question.c_str(), options, 2, 0, [this, kind, question](const int choice) {
    if (choice == 0) answer(kind, question);
    if (choice == 1) askQuestion();
  });
  requestUpdate();
}

void MossWorldActivity::answer(const world::Kind kind, std::string question) {
  auto editor = makeUniqueNoThrow<KeyboardEntryActivity>(
      renderer, mappedInput, "Name (or keep this one)",
      world::makeName(kind, MossWorldKit::store().genre(worldName), MossWorldKit::random()), world::MAX_NAME,
      InputType::Text);
  if (!editor) return;
  startActivityForResult(std::move(editor), [this, kind, question = std::move(question)](const ActivityResult& result) {
    if (result.isCancelled) return;
    world::Entry entry;
    const auto made = MossWorldKit::store().create(worldName, kind, std::get<KeyboardResult>(result.data).text,
                                                   question.c_str(), entry);
    nextMessage = world::messageFor(made);
    reload();
    if (made == world::Result::Ok) openPage(entry);
  });
}

void MossWorldActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  nav.selected = index;
  if (index == ROW_MAP) {
    openMap();
  } else if (index == ROW_QUESTION) {
    askQuestion();
  } else {
    openKind(static_cast<world::Kind>(index));
  }
}

bool MossWorldActivity::handleCustomInput() {
  if (MossPopup::input(popup, mappedInput, [this] { requestUpdate(); })) return true;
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
    } else if (key.special == S::Enter) {
      activateIndex(nav.selected);
      return true;
    } else if (key.ch == 'm' || key.ch == 'M') {
      openMap();
      return true;
    } else if (key.ch == 'q' || key.ch == 'Q') {
      askQuestion();
      return true;
    }
  }
  return false;
}

void MossWorldActivity::render(RenderLock&& lock) {
  if (popup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

void MossWorldActivity::buildScreen(UiScreen& screen) {
  MossWorldKit::setListMargins(renderer, screen);
  const fui::Rect body = screen.body();
  panel = fui::Rect{static_cast<int16_t>(body.right() - PANEL_W), body.y, PANEL_W, body.height};
  screen.insetContent(fui::Insets{0, PANEL_W, 0, 0});
  screen.frame().hit(fui::Rect{static_cast<int16_t>(panel.x + PANEL_PAD), panel.y, PREVIEW_W, PREVIEW_H}, ACTION_PANEL,
                     ROW_MAP, fui::InputTouch);
  fui::ButtonProps ask;
  ask.label = "Ask me a question";
  ask.action = ACTION_PANEL;
  ask.value = ROW_QUESTION;
  screen.button(ask, fui::Rect{static_cast<int16_t>(panel.x + PANEL_PAD), static_cast<int16_t>(panel.y + ASK_Y),
                               PREVIEW_W, ASK_H});
  fui::ListProps props;
  props.items = rowItems.data();
  props.count = static_cast<uint16_t>(rowItems.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  syncListViewport(screen, props);
  screen.list(props);
}

void MossWorldActivity::drawFooter() {
  UiListActivity::drawFooter();
  if (panel.empty()) return;
  const int bodyFont = uiScaleSpec().bodyFontId;
  const int x = panel.x + PANEL_PAD;
  int y = panel.y;
  if (mapState == world::MapState::Ready) {
    MossWorldInk ink(renderer);
    world::drawMap(ink, map, x, y, PREVIEW_CELL);
  } else {
    const char* hint = mapState == world::MapState::Missing
                           ? (mappedInput.hasTouch() ? "Tap to draw the map" : "Press M to draw the map")
                           : "Could not read the map";
    renderer.drawText(bodyFont, x + (PREVIEW_W - renderer.getTextWidth(bodyFont, hint)) / 2,
                      y + (PREVIEW_H - renderer.getLineHeight(bodyFont)) / 2, hint);
  }
  renderer.drawRect(x - 2, y - 2, PREVIEW_W + 4, PREVIEW_H + 4, 2, true);
  renderer.drawRoundedRect(x, panel.y + ASK_Y, PREVIEW_W, ASK_H, 2, UITheme::getInstance().isMoss() ? 0 : 8, true);
  y += PREVIEW_H + 14;
  char line[48];
  snprintf(line, sizeof(line), total == 1 ? "%d page" : "%d pages", total);
  renderer.drawText(bodyFont, x, y, line, true, EpdFontFamily::BOLD);
  y += renderer.getLineHeight(bodyFont) + 6;
  const char* note = !message.empty()         ? message.c_str()
                     : mappedInput.hasTouch() ? "Link pages with [[Name]]"
                                              : "M map, Q question, [[Name]] links";
  renderer.drawText(SMALL_FONT_ID, x, y, renderer.truncatedText(SMALL_FONT_ID, note, PREVIEW_W).c_str());
}
