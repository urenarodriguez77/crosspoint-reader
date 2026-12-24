#include "MossWorldEntriesActivity.h"

#include <BlePageTurner.h>
#include <Logging.h>
#include <Memory.h>

#include <utility>

#include "MossPopup.h"
#include "MossWorldKit.h"
#include "MossWorldMapActivity.h"
#include "MossWriterActivity.h"
#include "activities/RenderLock.h"
#include "activities/util/KeyboardEntryActivity.h"

namespace fui = freeink::ui;

namespace {
constexpr size_t MAX_LINE = 240;
}  // namespace

MossWorldEntriesActivity::MossWorldEntriesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                   std::string worldName, const world::Kind kind)
    : UiListActivity("MossWorldEntries", renderer, mappedInput),
      worldName(std::move(worldName)),
      showsLinks(false),
      center{kind, {}},
      header(world::folderOf(kind)),
      addLabel(std::string("+ New ") + world::singular(kind)) {}

MossWorldEntriesActivity::MossWorldEntriesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                   std::string worldName, world::Entry center)
    : UiListActivity("MossWorldLinks", renderer, mappedInput),
      worldName(std::move(worldName)),
      showsLinks(true),
      center(std::move(center)),
      header("Links: " + this->center.name) {}

void MossWorldEntriesActivity::onEnter() {
  UiListActivity::onEnter();
  reload();
}

void MossWorldEntriesActivity::onExit() {
  menu.dismiss();
  UiListActivity::onExit();
}

int MossWorldEntriesActivity::entryAt(const int row) const {
  const int index = showsLinks ? row : row - 1;
  return index >= 0 && index < static_cast<int>(entries.size()) ? index : -1;
}

void MossWorldEntriesActivity::reload(const std::string& select) {
  auto& store = MossWorldKit::store();
  std::vector<world::Entry> found;
  size_t split = 0;
  if (showsLinks) {
    found = store.linkedFrom(worldName, center);
    split = found.size();
    for (auto& e : store.linkingTo(worldName, center)) found.push_back(std::move(e));
  } else {
    found = store.entries(worldName, center.kind);
  }

  RenderLock lock(*this);
  entries = std::move(found);
  message = std::exchange(nextMessage, {});
  outgoing = split;
  values.clear();
  values.reserve(entries.size());
  rowItems.clear();
  rowItems.reserve(entries.size() + 1);
  if (!showsLinks || entries.empty()) {
    fui::ListItem first;
    first.label = showsLinks ? "No links yet" : addLabel.c_str();
    first.subtitle = !message.empty() ? message.c_str()
                     : showsLinks     ? "Write [[Name]] in a page to link to another page"
                                      : nullptr;
    first.bold = true;
    rowItems.push_back(first);
  }
  for (size_t i = 0; i < entries.size(); ++i) {
    const auto& e = entries[i];
    values.push_back(showsLinks ? world::singular(e.kind) : e.dated ? std::to_string(e.year) : std::string());
    fui::ListItem item;
    item.label = e.name.c_str();
    item.value = values.back().empty() ? nullptr : values.back().c_str();
    item.actionValue = static_cast<int16_t>(rowItems.size());
    if (showsLinks && i == 0 && outgoing > 0) item.sectionHeading = "This page links to";
    if (showsLinks && i == outgoing) item.sectionHeading = "Pages that link here";
    if (!select.empty() && e.name == select) nav.selected = static_cast<int>(rowItems.size());
    rowItems.push_back(item);
  }
  if (nav.selected >= listCount()) nav.selected = listCount() - 1;
  lock.unlock();
  requestUpdate();
}

void MossWorldEntriesActivity::report(const world::Result result, const char* done) {
  nextMessage = result == world::Result::Ok ? done : world::messageFor(result);
}

void MossWorldEntriesActivity::openPage(const world::Entry& entry) {
  auto writer = makeUniqueNoThrow<MossWriterActivity>(renderer, mappedInput,
                                                      MossWorldKit::store().pathOf(worldName, entry.kind, entry.name));
  if (!writer) {
    LOG_ERR("WORLD", "OOM: writer");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(writer), [this](const ActivityResult&) { reload(); });
}

void MossWorldEntriesActivity::openLinks(const world::Entry& entry) {
  auto links = makeUniqueNoThrow<MossWorldEntriesActivity>(renderer, mappedInput, worldName, entry);
  if (!links) {
    LOG_ERR("WORLD", "OOM: links");
    return;
  }
  startActivityForResult(std::move(links), [this](const ActivityResult&) { reload(); });
}

void MossWorldEntriesActivity::openOnMap(const world::Entry& entry) {
  auto map = makeUniqueNoThrow<MossWorldMapActivity>(renderer, mappedInput, worldName, entry.name);
  if (!map) {
    LOG_ERR("WORLD", "OOM: map");
    return;
  }
  startActivityForResult(std::move(map), [this](const ActivityResult&) { reload(); });
}

void MossWorldEntriesActivity::askNewName(std::string initial) {
  const bool offered = initial.empty();
  if (offered) initial = world::makeName(center.kind, MossWorldKit::store().genre(worldName), MossWorldKit::random());
  auto editor =
      makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, offered ? "Name (or keep this one)" : "Name",
                                               std::move(initial), world::MAX_NAME, InputType::Text);
  if (!editor) return;
  app.clearTapFlash();
  startActivityForResult(std::move(editor), [this](const ActivityResult& result) {
    if (result.isCancelled) return;
    world::Entry entry;
    const auto made = MossWorldKit::store().create(worldName, center.kind, std::get<KeyboardResult>(result.data).text,
                                                   nullptr, entry);
    report(made, "");
    reload(entry.name);
    if (made == world::Result::Ok) openPage(entry);
  });
}

void MossWorldEntriesActivity::askRename(const world::Entry& entry) {
  auto editor = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "Rename", entry.name, world::MAX_NAME,
                                                         InputType::Text);
  if (!editor) return;
  startActivityForResult(std::move(editor), [this, entry](const ActivityResult& result) {
    if (result.isCancelled) return;
    world::Entry renamed = entry;
    report(MossWorldKit::store().rename(worldName, renamed, std::get<KeyboardResult>(result.data).text),
           "Renamed. Links to it were updated.");
    reload(renamed.name);
  });
}

void MossWorldEntriesActivity::askLine(const world::Entry& entry) {
  auto editor =
      makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "Add a line", "", MAX_LINE, InputType::Text);
  if (!editor) return;
  startActivityForResult(std::move(editor), [this, entry](const ActivityResult& result) {
    if (result.isCancelled) return;
    const auto& text = std::get<KeyboardResult>(result.data).text;
    if (text.empty()) return;
    report(MossWorldKit::store().append(worldName, entry, text), "Line added.");
    reload(entry.name);
  });
}

void MossWorldEntriesActivity::askQuestion(const world::Entry& entry) {
  const std::string question =
      world::question(entry.kind, MossWorldKit::store().genre(worldName), MossWorldKit::random());
  const char* options[] = {"Answer it", "Another question"};
  menu.show(entry.name.c_str(), question.c_str(), options, 2, 0, [this, entry, question](const int choice) {
    if (choice == 1) askQuestion(entry);
    if (choice != 0) return;
    const auto added = MossWorldKit::store().append(worldName, entry, "> " + question + "\n\n");
    report(added, "");
    if (added != world::Result::Ok) {
      reload();
    } else if (bleturner::status().connected) {
      openPage(entry);
    } else {
      askLine(entry);
    }
  });
  requestUpdate();
}

void MossWorldEntriesActivity::openMenu(const world::Entry& entry) {
  enum Choice : uint8_t { Open, Question, Line, Links, OnMap, Rename, Trash };
  std::vector<const char*> labels = {"Open page", "Ask me a question", "Add a line", "Links"};
  std::vector<Choice> choices = {Open, Question, Line, Links};
  if (entry.kind == world::Kind::Place) {
    labels.push_back("Show on map");
    choices.push_back(OnMap);
  }
  labels.push_back("Rename");
  choices.push_back(Rename);
  labels.push_back("Move to trash");
  choices.push_back(Trash);
  app.clearTapFlash();
  menu.show(entry.name.c_str(), labels.data(), static_cast<int>(labels.size()), 0,
            [this, entry, choices = std::move(choices)](const int picked) {
              switch (choices[picked]) {
                case Open:
                  openPage(entry);
                  break;
                case Question:
                  askQuestion(entry);
                  break;
                case Line:
                  askLine(entry);
                  break;
                case Links:
                  openLinks(entry);
                  break;
                case OnMap:
                  openOnMap(entry);
                  break;
                case Rename:
                  askRename(entry);
                  break;
                case Trash:
                  report(MossWorldKit::store().trash(worldName, entry), "Moved to trash.");
                  reload();
                  break;
              }
            });
  requestUpdate();
}

void MossWorldEntriesActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  nav.selected = index;
  const int e = entryAt(index);
  if (e >= 0) {
    openMenu(entries[e]);
  } else if (!showsLinks) {
    askNewName({});
  }
}

bool MossWorldEntriesActivity::handleCustomInput() {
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
    } else if (key.special == S::Enter) {
      activateIndex(nav.selected);
      return true;
    } else if (key.special == S::Tab) {
      const int e = entryAt(nav.selected);
      if (e < 0) continue;
      openPage(entries[e]);
      return true;
    } else if (key.ch > ' ' && !showsLinks) {
      askNewName(std::string(1, key.ch));
      return true;
    }
  }
  return false;
}

void MossWorldEntriesActivity::render(RenderLock&& lock) {
  if (menu.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

void MossWorldEntriesActivity::buildScreen(UiScreen& screen) {
  MossWorldKit::setListMargins(renderer, screen);
  fui::ListProps props;
  props.items = rowItems.data();
  props.count = static_cast<uint16_t>(rowItems.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  syncListViewport(screen, props);
  screen.list(props);
}
