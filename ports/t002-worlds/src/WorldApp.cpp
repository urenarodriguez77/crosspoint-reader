#include "WorldApp.h"

#include <MossText.h>

#include <algorithm>
#include <cctype>
#include <cstring>

namespace {
constexpr int BAR_H = 27;
constexpr int FOOT_Y = Canvas::H - 21;
constexpr int ROW_H = 25;
constexpr int BODY_Y = BAR_H + 3;
constexpr int ROWS = (FOOT_Y - BODY_Y) / ROW_H;
constexpr uint32_t SAVE_AFTER_MS = 4000;
constexpr size_t MAX_PREVIEW = 600;
constexpr int MAP_CELL = 12;
constexpr int MAP_X = 2;
constexpr int MAP_Y = Canvas::H - MAP_CELL * world::Map::H - 2;
constexpr int MAP_RIGHT = MAP_X + MAP_CELL * world::Map::W;

bool isUp(const KeyPress& k) { return k.key == Key::Up || k.key == Key::Previous; }
bool isDown(const KeyPress& k) { return k.key == Key::Down || k.key == Key::Next; }

// The letter of a shortcut in lower case, or 0.
char letter(const KeyPress& k) {
  return k.key == Key::Char && !k.ctrl ? static_cast<char>(tolower(static_cast<unsigned char>(k.ch))) : '\0';
}

int wrapped(const int value, const int count) { return count <= 0 ? 0 : (value % count + count) % count; }

// First row to show so the selected one stays on screen.
int firstRow(const int selected, const int count, const int rows) {
  return std::clamp(selected - rows / 2, 0, std::max(0, count - rows));
}

bool contains(const std::string& text, const std::string& part) {
  const auto it = std::search(text.begin(), text.end(), part.begin(), part.end(), [](const char a, const char b) {
    return tolower(static_cast<unsigned char>(a)) == tolower(static_cast<unsigned char>(b));
  });
  return it != text.end();
}

void drawRow(Canvas& canvas, const int x, const int y, const int w, const std::string& label, const std::string& value,
             const bool selected, const bool focused) {
  int right = x + w - 8;
  if (!value.empty()) {
    right -= smallFace().width(value);
    canvas.text(smallFace(), right, y + 3, value);
    right -= 8;
  }
  canvas.textIn(selected ? boldFace() : uiFace(), x + 8, y, right - x - 8, label);
  if (selected && focused) {
    canvas.invert(x, y, w, ROW_H);
  } else if (selected) {
    canvas.frame(x, y, w, ROW_H);
  }
}

// Word-wrapped text for previews. Returns the y after the last line.
int drawWrapped(Canvas& canvas, const Face& face, const int x, int y, const int w, const int bottom,
                const std::string_view text) {
  const int lineH = face.lineHeight();
  size_t start = 0;
  while (start < text.size() && y + lineH <= bottom) {
    size_t at = start;
    size_t end = start;
    size_t next = text.size();
    int used = 0;
    while (true) {
      if (at >= text.size() || text[at] == '\n') {
        end = at;
        next = at + 1;
        break;
      }
      const size_t here = at;
      used += face.advance(text, at);
      if (text[here] == ' ') {
        end = here;
        next = at;
      }
      if (used > w * 16) {
        if (end == start) end = next = here;
        if (next <= start) next = end = at;
        break;
      }
    }
    canvas.text(face, x, y, text.substr(start, end - start));
    y += lineH;
    start = next;
  }
  return y;
}
}  // namespace

WorldApp::WorldApp(world::Files& files, const uint32_t seed) : store(files), random(seed) { loadWorlds(); }

bool WorldApp::takeScreenChanged() {
  const bool was = screenChanged;
  screenChanged = false;
  return was;
}

void WorldApp::go(const Screen next) {
  screen = next;
  screenChanged = true;
}

void WorldApp::say(const world::Result result, const char* done) {
  status = result == world::Result::Ok ? done : world::messageFor(result);
}

// --- Popups --------------------------------------------------------------------

void WorldApp::ask(std::string title, std::string note, std::vector<std::string> options, std::function<void(int)> done,
                   const bool filters) {
  popup = {};
  popup.open = true;
  popup.filters = filters;
  popup.title = std::move(title);
  popup.note = std::move(note);
  popup.options = std::move(options);
  popup.done = std::move(done);
  filterPopup();
}

void WorldApp::filterPopup() {
  popup.shown.clear();
  for (size_t i = 0; i < popup.options.size(); ++i) {
    if (popup.filter.empty() || contains(popup.options[i], popup.filter)) popup.shown.push_back(static_cast<int>(i));
  }
  popup.selected = 0;
}

void WorldApp::askText(std::string title, std::string text, std::function<void(const std::string&)> done) {
  prompt = {};
  prompt.open = true;
  prompt.fresh = !text.empty();
  prompt.title = std::move(title);
  prompt.text = std::move(text);
  prompt.done = std::move(done);
}

void WorldApp::popupKey(const KeyPress& key) {
  const auto count = static_cast<int>(popup.shown.size());
  if (key.key == Key::Escape || key.key == Key::Menu) {
    popup.open = false;
  } else if (isUp(key)) {
    popup.selected = wrapped(popup.selected - 1, count);
  } else if (isDown(key)) {
    popup.selected = wrapped(popup.selected + 1, count);
  } else if (key.key == Key::Enter) {
    if (count == 0) return;
    // The choice may open another popup, so close this one first.
    const int choice = popup.shown[popup.selected];
    const auto done = std::move(popup.done);
    popup.open = false;
    done(choice);
  } else if (popup.filters && key.key == Key::Char && !key.ctrl) {
    popup.filter += key.ch;
    filterPopup();
  } else if (popup.filters && key.key == Key::Backspace && !popup.filter.empty()) {
    popup.filter.pop_back();
    filterPopup();
  }
}

void WorldApp::promptKey(const KeyPress& key) {
  if (key.key == Key::Escape) {
    prompt.open = false;
  } else if (key.key == Key::Enter) {
    const auto done = std::move(prompt.done);
    const std::string text = std::move(prompt.text);
    prompt.open = false;
    done(text);
  } else if (key.key == Key::Backspace) {
    prompt.fresh = false;
    if (!prompt.text.empty()) prompt.text.erase(MossText::prevChar(prompt.text, prompt.text.size()));
  } else if (key.key == Key::Char && !key.ctrl) {
    if (prompt.fresh) prompt.text.clear();
    prompt.fresh = false;
    if (prompt.text.size() < world::MAX_NAME) prompt.text += key.ch;
  } else if (key.key == Key::Right || key.key == Key::End) {
    prompt.fresh = false;  // keep the suggestion and add to it
  }
}

void WorldApp::press(const KeyPress& key, const uint32_t nowMs) {
  if (popup.open) {
    popupKey(key);
  } else if (prompt.open) {
    promptKey(key);
  } else {
    if (screen != Screen::Page) status.clear();
    switch (screen) {
      case Screen::Worlds:
        worldsKey(key);
        break;
      case Screen::World:
        worldKey(key);
        break;
      case Screen::Page:
        pageKey(key);
        break;
      case Screen::Map:
        mapKey(key);
        break;
      case Screen::Links:
        linksKey(key);
        break;
    }
  }
  lastTyped = nowMs;
}

bool WorldApp::tick(const uint32_t nowMs) {
  if (!dirty && !mapDirty) return false;
  if (nowMs - lastTyped < SAVE_AFTER_MS) return false;
  lastTyped = nowMs;  // on failure, wait before the next try
  saveNow();
  return true;
}

bool WorldApp::saveNow() {
  if (mapDirty) saveMap();
  if (dirty) savePage();
  return !dirty && !mapDirty;
}

// --- Worlds --------------------------------------------------------------------

void WorldApp::loadWorlds(const std::string& select) {
  worlds = store.worlds();
  for (size_t i = 0; i < worlds.size(); ++i) {
    if (worlds[i] == select) worldRow = static_cast<int>(i);
  }
  worldRow = std::clamp(worldRow, 0, static_cast<int>(worlds.size()));
}

void WorldApp::newWorld() {
  askText("Name your world", {}, [this](const std::string& text) {
    std::string made;
    const auto result = store.createWorld(text, made);
    say(result, "");
    loadWorlds(made);
    if (result == world::Result::Ok) openWorld(made);
  });
}

void WorldApp::openWorld(const std::string& world) {
  if (mapDirty) saveMap();
  mapDirty = false;
  name = world;
  kindRow = 0;
  inEntries = false;
  entryRow = 0;
  store.counts(name, counts);
  readMap();
  loadKind();
  go(Screen::World);
}

void WorldApp::worldMenu() {
  if (worldRow >= static_cast<int>(worlds.size())) return;
  const std::string chosen = worlds[worldRow];
  ask(chosen, {}, {"Open", "Rename", "Move to trash"}, [this, chosen](const int choice) {
    if (choice == 0) openWorld(chosen);
    if (choice == 1) {
      askText("Rename world", chosen, [this, chosen](const std::string& text) {
        say(store.renameWorld(chosen, text), "Renamed.");
        loadWorlds(world::safeName(text));
      });
    }
    if (choice == 2) {
      say(store.trashWorld(chosen), "Moved to trash.");
      loadWorlds();
    }
  });
}

void WorldApp::worldsKey(const KeyPress& key) {
  const auto rows = static_cast<int>(worlds.size()) + 1;
  if (isUp(key)) worldRow = wrapped(worldRow - 1, rows);
  if (isDown(key)) worldRow = wrapped(worldRow + 1, rows);
  if (key.key == Key::Enter || key.key == Key::Right) {
    if (worldRow < static_cast<int>(worlds.size())) {
      openWorld(std::string(worlds[worldRow]));
    } else {
      newWorld();
    }
  }
  if (letter(key) == 'n') newWorld();
  if (key.key == Key::Menu || key.key == Key::Delete || letter(key) == 'r') worldMenu();
}

// --- One world -----------------------------------------------------------------

const world::Entry* WorldApp::current() const {
  return kindRow > 0 && entryRow < static_cast<int>(entries.size()) ? &entries[entryRow] : nullptr;
}

void WorldApp::loadPreview() {
  preview.clear();
  if (const world::Entry* entry = current()) {
    std::string text;
    if (store.readPage(name, *entry, text)) preview = text.substr(0, MAX_PREVIEW);
  }
}

void WorldApp::loadKind(const std::string& select) {
  if (kindRow == 0) {
    entries.clear();
    preview.clear();
    return;
  }
  entries = store.entries(name, kind());
  counts[kindRow - 1] = static_cast<int>(entries.size());
  for (size_t i = 0; i < entries.size(); ++i) {
    if (entries[i].name == select) entryRow = static_cast<int>(i);
  }
  entryRow = std::clamp(entryRow, 0, static_cast<int>(entries.size()));
  loadPreview();
}

void WorldApp::moveKind(const int step) {
  kindRow = wrapped(kindRow + step, world::KIND_COUNT + 1);
  entryRow = 0;
  loadKind();
}

void WorldApp::moveEntry(const int step) {
  entryRow = wrapped(entryRow + step, static_cast<int>(entries.size()) + 1);
  loadPreview();
}

void WorldApp::newEntry(std::string suggestion, const char* question) {
  const world::Kind made = kind();
  askText(std::string("Name the ") + world::singular(made), std::move(suggestion),
          [this, made, question](const std::string& text) {
            world::Entry entry;
            const auto result = store.create(name, made, text, question, entry);
            say(result, "");
            if (result != world::Result::Ok) return;
            inEntries = true;
            loadKind(entry.name);
            openPage(entry);
          });
}

void WorldApp::renameEntry() {
  if (!current()) return;
  const world::Entry entry = *current();
  askText("Rename", entry.name, [this, entry](const std::string& text) {
    world::Entry renamed = entry;
    say(store.rename(name, renamed, text), "Renamed. Links to it were updated.");
    if (kindRow == 1) readMap();
    loadKind(renamed.name);
  });
}

void WorldApp::trashEntry() {
  if (!current()) return;
  const world::Entry entry = *current();
  ask("Move \"" + entry.name + "\" to trash?", "A computer can bring it back from moss/worlds/.trash",
      {"Keep it", "Move to trash"}, [this, entry](const int choice) {
        if (choice != 1) return;
        say(store.trash(name, entry), "Moved to trash.");
        if (kindRow == 1) readMap();
        loadKind();
      });
}

// A question to start from, for any kind of page.
void WorldApp::surprise() {
  const auto picked = static_cast<world::Kind>(random.below(world::KIND_COUNT));
  const char* question = world::question(picked, random);
  ask(std::string("A question for ") + world::folderOf(picked), question, {"Answer in a new page", "Another question"},
      [this, picked, question](const int choice) {
        if (choice == 1) {
          surprise();
          return;
        }
        kindRow = static_cast<int>(picked) + 1;
        entryRow = 0;
        loadKind();
        newEntry(world::makeName(picked, random), question);
      });
}

void WorldApp::entryMenu() {
  if (!current()) {
    std::vector<std::string> options = {"Open the map", "Ask me a question"};
    if (kindRow > 0) options.push_back(std::string("New ") + world::singular(kind()));
    ask(name, {}, std::move(options), [this](const int choice) {
      if (choice == 0) openMap();
      if (choice == 1) surprise();
      if (choice == 2) newEntry(world::makeName(kind(), random));
    });
    return;
  }
  const world::Entry entry = *current();
  std::vector<std::string> options = {"Open page", "Links", "Rename", "Move to trash", "Ask me a question"};
  if (entry.kind == world::Kind::Place) options.push_back("Show on map");
  ask(entry.name, {}, std::move(options), [this, entry](const int choice) {
    if (choice == 0) openPage(entry);
    if (choice == 1) openLinks(entry);
    if (choice == 2) renameEntry();
    if (choice == 3) trashEntry();
    if (choice == 4) surprise();
    if (choice == 5) openMap(entry.name);
  });
}

void WorldApp::worldKey(const KeyPress& key) {
  const char c = letter(key);
  if (c == 'm') {
    openMap(kindRow == 1 && inEntries && current() ? current()->name : std::string());
    return;
  }
  if (c == 'q') {
    surprise();
    return;
  }
  if (c == 'n') {
    if (kindRow == 0) moveKind(1);
    newEntry(world::makeName(kind(), random));
    return;
  }
  if (key.key == Key::Menu) {
    entryMenu();
    return;
  }
  if (!inEntries) {
    if (isUp(key)) moveKind(-1);
    if (isDown(key)) moveKind(1);
    if (key.key == Key::Escape) {
      loadWorlds(name);
      go(Screen::Worlds);
    }
    if (key.key == Key::Enter || key.key == Key::Right || key.key == Key::Tab) {
      if (kindRow == 0) {
        openMap();
      } else {
        inEntries = true;
      }
    }
    return;
  }
  if (isUp(key)) moveEntry(-1);
  if (isDown(key)) moveEntry(1);
  if (key.key == Key::PageUp) moveEntry(-std::min(ROWS, entryRow));
  if (key.key == Key::PageDown) moveEntry(std::min(ROWS, static_cast<int>(entries.size()) - entryRow));
  if (key.key == Key::Escape || key.key == Key::Left) inEntries = false;
  if (key.key == Key::Enter || key.key == Key::Right) {
    if (current()) {
      openPage(world::Entry(*current()));
    } else {
      newEntry(world::makeName(kind(), random));
    }
  }
  if (c == 'r') renameEntry();
  if (c == 'x' || key.key == Key::Delete) trashEntry();
  if (c == 'l' && current()) openLinks(world::Entry(*current()));
}

// --- A page --------------------------------------------------------------------

void WorldApp::openPage(const world::Entry& entry) {
  std::string text;
  if (!store.readPage(name, entry, text)) {
    say("Could not open the page.");
    return;
  }
  if (screen != Screen::Page) pageFrom = screen;
  page = entry;
  editor.open(std::move(text));
  dirty = failed = false;
  status.clear();
  go(Screen::Page);
}

bool WorldApp::savePage() {
  if (!dirty) return true;
  failed = !store.writePage(name, page, editor.text());
  if (!failed) dirty = false;
  status = failed ? "NOT SAVED - check the card" : "Saved";
  return !failed;
}

void WorldApp::leavePage() {
  if (!savePage()) {
    ask("The page could not be saved", "Is the card in? Your text is still here.", {"Try again", "Lose the changes"},
        [this](const int choice) {
          if (choice == 1) dirty = false;
          leavePage();
        });
    return;
  }
  if (!pagesBefore.empty()) {
    const world::Entry previous = pagesBefore.back();
    pagesBefore.pop_back();
    openPage(previous);
    if (page.name == previous.name) return;
  }
  status.clear();
  if (pageFrom == Screen::Links) {
    openLinks(world::Entry(linksOf));
    return;
  }
  if (kindRow > 0) loadKind(std::string(current() ? current()->name : std::string()));
  go(pageFrom);
}

void WorldApp::insertText(const std::string& text) {
  if (!editor.insert(text)) {
    say("This page is full (64 KB). Start another one.");
    return;
  }
  dirty = true;
  if (!failed) status.clear();
}

void WorldApp::insertQuestion() {
  const char* question = world::question(page.kind, random);
  ask("A question for this page", question, {"Put it on the page", "Another question"},
      [this, question](const int choice) {
        if (choice == 1) {
          insertQuestion();
          return;
        }
        const std::string& text = editor.text();
        const size_t at = editor.cursor();
        std::string block;
        if (at > 0) block = text[at - 1] == '\n' ? "\n" : "\n\n";
        insertText(block + "> " + question + "\n\n");
      });
}

void WorldApp::insertLink(const bool bracketsTyped) {
  std::vector<std::string> names;
  for (int k = 0; k < world::KIND_COUNT; ++k) {
    for (auto& entry : store.entries(name, static_cast<world::Kind>(k))) {
      if (entry.name != page.name) names.push_back(std::move(entry.name));
    }
  }
  if (names.empty()) return;
  auto options = names;
  ask(
      "Link to", "Type to search", std::move(options),
      [this, bracketsTyped, names = std::move(names)](const int choice) {
        insertText((bracketsTyped ? "" : "[[") + names[choice] + "]]");
      },
      true);
}

// Opens the page linked under the cursor.
void WorldApp::followLink() {
  const std::string& text = editor.text();
  const size_t at = std::min(editor.cursor(), text.size());
  const size_t open = text.rfind("[[", at);
  const size_t close = open == std::string::npos ? open : text.find("]]", open);
  if (close == std::string::npos || close + 2 < at || text.find('\n', open) < close) {
    say("Put the cursor in a [[link]] first");
    return;
  }
  const auto linked = world::linksIn(std::string_view(text).substr(open, close + 2 - open));
  world::Entry target;
  if (linked.empty() || !store.find(name, linked.front(), target)) {
    say("That page does not exist yet");
    return;
  }
  if (!savePage()) return;
  pagesBefore.push_back(page);
  openPage(target);
}

void WorldApp::pageMenu() {
  ask(page.name, {}, {"Ask me a question", "Add a link", "Open the link at the cursor", "Save and close"},
      [this](const int choice) {
        if (choice == 0) insertQuestion();
        if (choice == 1) insertLink(false);
        if (choice == 2) followLink();
        if (choice == 3) leavePage();
      });
}

void WorldApp::pageKey(const KeyPress& key) {
  if (key.ctrl) {
    switch (tolower(static_cast<unsigned char>(key.ch))) {
      case 'q':
        insertQuestion();
        break;
      case 'l':
        insertLink(false);
        break;
      case 'g':
        followLink();
        break;
      case 's':
        savePage();
        break;
      default:
        break;
    }
    return;
  }
  switch (key.key) {
    case Key::Char: {
      insertText(std::string(1, key.ch));
      const size_t at = editor.cursor();
      if (key.ch == '[' && at >= 2 && editor.text()[at - 2] == '[') insertLink(true);
      break;
    }
    case Key::Enter:
      insertText("\n");
      break;
    case Key::Tab:
      insertText("  ");
      break;
    case Key::Backspace:
    case Key::Delete: {
      const size_t size = editor.text().size();
      if (key.key == Key::Delete) {
        editor.erase();
      } else {
        editor.backspace();
      }
      if (editor.text().size() != size) {
        dirty = true;
        if (!failed) status.clear();
      }
      break;
    }
    case Key::Left:
      editor.left();
      break;
    case Key::Right:
      editor.right();
      break;
    case Key::Up:
    case Key::Previous:
      editor.vertical(-1);
      break;
    case Key::Down:
    case Key::Next:
      editor.vertical(1);
      break;
    case Key::PageUp:
      editor.vertical(-7);
      break;
    case Key::PageDown:
      editor.vertical(7);
      break;
    case Key::Home:
      editor.home();
      break;
    case Key::End:
      editor.end();
      break;
    case Key::Menu:
      pageMenu();
      break;
    case Key::Escape:
      leavePage();
      break;
  }
}

// --- Links ---------------------------------------------------------------------

void WorldApp::openLinks(const world::Entry& entry) {
  linksOf = entry;
  links = store.linkedFrom(name, entry);
  outgoing = links.size();
  for (auto& e : store.linkingTo(name, entry)) links.push_back(std::move(e));
  linkRow = std::clamp(linkRow, 0, std::max(0, static_cast<int>(links.size()) - 1));
  go(Screen::Links);
}

void WorldApp::linksKey(const KeyPress& key) {
  const auto count = static_cast<int>(links.size());
  if (isUp(key)) linkRow = wrapped(linkRow - 1, count);
  if (isDown(key)) linkRow = wrapped(linkRow + 1, count);
  if (key.key == Key::Enter && count > 0) openPage(world::Entry(links[linkRow]));
  if (key.key == Key::Escape || key.key == Key::Left) {
    linkRow = 0;
    loadKind(linksOf.name);
    go(Screen::World);
  }
}

// --- Map -----------------------------------------------------------------------

void WorldApp::readMap() {
  if (mapDirty) return;  // the map in memory is newer than the card
  const auto state = store.loadMap(name, map);
  mapReady = state == world::MapState::Ready;
  mapDamaged = state == world::MapState::Unreadable;
}

void WorldApp::openMap(const std::string& place) {
  readMap();
  tool = 0;
  penDown = canUndo = false;
  placing.clear();
  go(Screen::Map);
  if (mapDamaged) return;
  if (!mapReady) {
    map = {};
    map.generate(random.next());
    mapReady = true;
    saveMap();
  }
  if (place.empty()) return;
  if (const world::Pin* pin = map.pinOf(place)) {
    cursorX = pin->x;
    cursorY = pin->y;
  } else {
    placing = place;
  }
}

void WorldApp::saveMap() {
  mapDirty = !mapDamaged && !store.saveMap(name, map);
  if (mapDirty) say("NOT SAVED - check the card");
}

void WorldApp::undo() {
  if (!canUndo) {
    say("Nothing to undo");
    return;
  }
  for (int y = 0; y < world::Map::H; ++y) {
    for (int x = 0; x < world::Map::W; ++x) std::swap(before[y][x], map.tiles[y][x]);
  }
  mapDirty = true;
}

void WorldApp::paint() {
  const auto terrain = static_cast<world::Terrain>(tool - 1);
  if (map.tiles[cursorY][cursorX] == terrain) return;
  // Kept only once something changes, so an empty stroke does not use up the undo.
  if (strokeStart) memcpy(before, map.tiles, sizeof(before));
  strokeStart = false;
  canUndo = true;
  map.tiles[cursorY][cursorX] = terrain;
  mapDirty = true;
}

void WorldApp::moveCursor(const int dx, const int dy) {
  cursorX = std::clamp(cursorX + dx, 0, world::Map::W - 1);
  cursorY = std::clamp(cursorY + dy, 0, world::Map::H - 1);
  if (penDown) paint();
}

void WorldApp::pickTool(const int next) {
  tool = next;
  penDown = false;
  placing.clear();
}

void WorldApp::newLand() {
  ask("New land?", "The land changes. Your pins stay where they are.", {"Keep this map", "Make new land"},
      [this](const int choice) {
        if (choice != 1) return;
        memcpy(before, map.tiles, sizeof(before));
        canUndo = true;
        map.generate(random.next());
        saveMap();
        if (!mapDirty) say("New land. U brings the old one back.");
      });
}

void WorldApp::pinHere(const std::string& place) {
  if (!map.setPin(place, cursorX, cursorY)) {
    say("That spot is taken");
    return;
  }
  placing.clear();
  saveMap();
}

void WorldApp::newPlaceHere() {
  askText("Name the place", world::makeName(world::Kind::Place, random), [this](const std::string& text) {
    world::Entry entry;
    const auto result = store.create(name, world::Kind::Place, text, nullptr, entry);
    say(result, "");
    if (result != world::Result::Ok) return;
    ++counts[0];
    pinHere(entry.name);
  });
}

void WorldApp::useTool() {
  if (!placing.empty()) {
    pinHere(std::string(placing));
    return;
  }
  if (tool > 0) {
    penDown = !penDown;
    if (penDown) {
      strokeStart = true;
      paint();
    } else {
      saveMap();
    }
    return;
  }
  if (const world::Pin* pin = map.pinAt(cursorX, cursorY)) {
    const std::string place = pin->place;
    ask(place, {}, {"Open page", "Move", "Take off the map"}, [this, place](const int choice) {
      if (choice == 1) placing = place;
      if (choice == 2) {
        map.removePin(place);
        saveMap();
      }
      if (choice != 0) return;
      world::Entry entry;
      if (store.find(name, place, entry)) {
        openPage(entry);
      } else {
        say("This place has no page any more");
      }
    });
    return;
  }
  std::vector<std::string> names = {"+ New place"};
  for (auto& entry : store.entries(name, world::Kind::Place)) {
    if (!map.pinOf(entry.name)) names.push_back(std::move(entry.name));
  }
  if (names.size() == 1) {
    newPlaceHere();
    return;
  }
  auto options = names;
  ask("Which place is here?", {}, std::move(options), [this, names = std::move(names)](const int choice) {
    if (choice == 0) {
      newPlaceHere();
    } else {
      pinHere(names[choice]);
    }
  });
}

void WorldApp::mapMenu() {
  std::vector<std::string> options = {"Places"};
  for (int t = 0; t < world::TERRAIN_COUNT; ++t) {
    options.push_back(std::string("Paint ") + world::terrainName(static_cast<world::Terrain>(t)));
  }
  options.push_back("Undo");
  options.push_back("New land");
  ask("Map tools", {}, std::move(options), [this](const int choice) {
    if (choice <= world::TERRAIN_COUNT) pickTool(choice);
    if (choice == world::TERRAIN_COUNT + 1) undo();
    if (choice == world::TERRAIN_COUNT + 2) newLand();
  });
}

void WorldApp::mapKey(const KeyPress& key) {
  if (key.key == Key::Escape) {
    if (penDown) {
      penDown = false;
      saveMap();
      return;
    }
    if (!placing.empty()) {
      placing.clear();
      return;
    }
    if (mapDirty) saveMap();
    if (mapDirty) return;  // the message says why
    loadKind(std::string(current() ? current()->name : std::string()));
    go(Screen::World);
    return;
  }
  if (mapDamaged) return;
  const char c = letter(key);
  if (key.key == Key::Left) moveCursor(-1, 0);
  if (key.key == Key::Right) moveCursor(1, 0);
  if (key.key == Key::Up) moveCursor(0, -1);
  if (key.key == Key::Down) moveCursor(0, 1);
  if (key.key == Key::Next || key.key == Key::Previous) {
    // The knob walks along the rows.
    constexpr int TILES = world::Map::W * world::Map::H;
    const int next = wrapped(cursorY * world::Map::W + cursorX + (key.key == Key::Next ? 1 : -1), TILES);
    cursorX = next % world::Map::W;
    cursorY = next / world::Map::W;
    if (penDown) paint();
  }
  if (key.key == Key::Enter || c == ' ') useTool();
  if (key.key == Key::Tab) pickTool(wrapped(tool + 1, world::TERRAIN_COUNT + 1));
  if (c >= '0' && c <= '9') pickTool(c - '0');
  if (c == 'u') undo();
  if (c == 'g') newLand();
  if (key.key == Key::Menu) mapMenu();
}

// --- Drawing -------------------------------------------------------------------

void WorldApp::drawBar(Canvas& canvas, const std::string& title, const std::string& hint) {
  canvas.fill(0, 0, Canvas::W, BAR_H, true);
  canvas.textIn(boldFace(), 8, 1, Canvas::W / 2 - 16, title, false);
  std::string right = keyboard;
  if (battery >= 0) right += (right.empty() ? "" : "   ") + std::to_string(battery) + "%";
  int x = Canvas::W - 8 - smallFace().width(right);
  canvas.text(smallFace(), x, 4, right, false);
  const std::string& middle = status.empty() ? hint : status;
  x -= smallFace().width(middle) + 24;
  canvas.text(smallFace(), std::max(x, Canvas::W / 2), 4, middle, false);
}

namespace {
void drawFoot(Canvas& canvas, const char* keys) {
  canvas.fill(0, FOOT_Y - 1, Canvas::W, 1, true);
  canvas.text(smallFace(), 8, FOOT_Y, keys);
}
}  // namespace

void WorldApp::drawWorlds(Canvas& canvas) {
  drawBar(canvas, "Worlds", {});
  const auto rows = static_cast<int>(worlds.size()) + 1;
  const int first = firstRow(worldRow, rows, ROWS);
  for (int i = 0; i < ROWS && first + i < rows; ++i) {
    const int row = first + i;
    drawRow(canvas, 4, BODY_Y + i * ROW_H, 380, row < rows - 1 ? worlds[row] : "+ New world", {}, row == worldRow,
            true);
  }
  drawWrapped(canvas, uiFace(), 420, BODY_Y + 4, 360, FOOT_Y,
              "A world is a folder of pages: places, people, factions, creatures, items, lore and events, with a map "
              "to put them on.\n\nWrite [[Name]] in a page to link it to another one.");
  drawFoot(canvas, "Enter open    N new    R rename or trash");
}

void WorldApp::drawWorld(Canvas& canvas) {
  constexpr int KINDS_W = 158;
  constexpr int LIST_X = KINDS_W + 6;
  constexpr int LIST_W = 262;
  constexpr int VIEW_X = LIST_X + LIST_W + 12;
  constexpr int VIEW_W = Canvas::W - VIEW_X - 8;
  drawBar(canvas, name, {});
  for (int row = 0; row <= world::KIND_COUNT; ++row) {
    drawRow(canvas, 2, BODY_Y + row * ROW_H, KINDS_W - 2,
            row == 0 ? "Map" : world::folderOf(static_cast<world::Kind>(row - 1)),
            row == 0 ? std::string() : std::to_string(counts[row - 1]), row == kindRow, !inEntries);
  }
  canvas.fill(LIST_X - 4, BAR_H, 1, FOOT_Y - BAR_H, true);
  if (kindRow == 0) {
    constexpr int CELL = 10;
    if (mapReady) {
      world::drawMap(canvas, map, LIST_X + 100, BODY_Y + 8, CELL);
      canvas.frame(LIST_X + 98, BODY_Y + 6, CELL * world::Map::W + 4, CELL * world::Map::H + 4, 2);
    } else {
      canvas.text(uiFace(), LIST_X + 40, BODY_Y + 80,
                  mapDamaged ? "Could not read map.txt. Check the card." : "Press Enter to draw the map.");
    }
    drawFoot(canvas, "Enter map    Q ask me a question    N new page    Esc worlds");
    return;
  }
  const auto rows = static_cast<int>(entries.size()) + 1;
  const int first = firstRow(entryRow, rows, ROWS);
  for (int i = 0; i < ROWS && first + i < rows; ++i) {
    const int row = first + i;
    const bool add = row == rows - 1;
    drawRow(canvas, LIST_X, BODY_Y + i * ROW_H, LIST_W,
            add ? std::string("+ New ") + world::singular(kind()) : entries[row].name,
            !add && entries[row].dated ? std::to_string(entries[row].year) : std::string(),
            inEntries && row == entryRow, true);
  }
  canvas.fill(VIEW_X - 8, BAR_H, 1, FOOT_Y - BAR_H, true);
  if (current()) {
    canvas.textIn(boldFace(), VIEW_X, BODY_Y, VIEW_W, current()->name);
    drawWrapped(canvas, smallFace(), VIEW_X, BODY_Y + 28, VIEW_W, FOOT_Y - 2,
                preview.empty() ? std::string_view("This page is empty.") : std::string_view(preview));
  }
  drawFoot(canvas, inEntries ? "Enter write    N new    R rename    L links    M map    X trash    Q question"
                             : "Enter list    N new    M map    Q ask me a question    Esc worlds");
}

void WorldApp::drawPage(Canvas& canvas) {
  drawBar(canvas, page.name + (dirty ? " *" : ""), "Ctrl  Q question   L link   G go to link");
  editor.draw(canvas, 14, BAR_H + 3, Canvas::W - 28, Canvas::H - BAR_H - 3);
}

void WorldApp::drawLinks(Canvas& canvas) {
  drawBar(canvas, "Links: " + linksOf.name, {});
  const auto count = static_cast<int>(links.size());
  if (count == 0) {
    canvas.text(uiFace(), 14, BODY_Y + 10, "No links yet. Write [[Name]] in a page to link to another page.");
  }
  const int first = firstRow(linkRow, count, ROWS);
  for (int i = 0; i < ROWS && first + i < count; ++i) {
    const int row = first + i;
    const bool out = row < static_cast<int>(outgoing);
    canvas.text(smallFace(), 12, BODY_Y + i * ROW_H + 3, out ? "links to" : "linked from");
    drawRow(canvas, 110, BODY_Y + i * ROW_H, 500, links[row].name, world::singular(links[row].kind), row == linkRow,
            true);
  }
  drawFoot(canvas, "Enter open    Esc back");
}

void WorldApp::drawMapScreen(Canvas& canvas) {
  constexpr int SIDE_X = MAP_RIGHT + 14;
  drawBar(canvas, name, {});
  if (mapDamaged) {
    canvas.text(uiFace(), 14, BODY_Y + 10, "map.txt is damaged. Fix or delete it on a computer.");
    return;
  }
  world::drawMap(canvas, map, MAP_X, MAP_Y, MAP_CELL);
  for (const auto& pin : map.pins) {
    const int width = smallFace().width(pin.place);
    int x = MAP_X + (pin.x + 1) * MAP_CELL + 2;
    if (x + width + 2 > MAP_RIGHT) x = MAP_X + pin.x * MAP_CELL - width - 4;
    const int y = std::max(MAP_Y, MAP_Y + pin.y * MAP_CELL + (MAP_CELL - smallFace().lineHeight()) / 2);
    canvas.fill(x - 1, y + 2, width + 3, smallFace().lineHeight() - 3, false);
    canvas.text(smallFace(), x, y, pin.place);
  }
  const int cx = MAP_X + cursorX * MAP_CELL;
  const int cy = MAP_Y + cursorY * MAP_CELL;
  for (int ring = 4; ring > 0; --ring) {
    // White, then black, so the cursor shows on any terrain.
    const bool black = ring <= (penDown ? 4 : 3);
    const int size = MAP_CELL + 2 * ring;
    canvas.fill(cx - ring, cy - ring, size, 1, black);
    canvas.fill(cx - ring, cy + MAP_CELL + ring - 1, size, 1, black);
    canvas.fill(cx - ring, cy - ring, 1, size, black);
    canvas.fill(cx + MAP_CELL + ring - 1, cy - ring, 1, size, black);
  }
  // The cursor's frame may hang over the map's edge; the side panel covers it.
  canvas.fill(MAP_RIGHT, BAR_H, Canvas::W - MAP_RIGHT, Canvas::H - BAR_H, false);
  canvas.frame(MAP_X - 1, MAP_Y - 1, MAP_CELL * world::Map::W + 2, MAP_CELL * world::Map::H + 2);

  std::string doing;
  if (!placing.empty()) {
    doing = "Place " + placing;
  } else if (tool == 0) {
    const world::Pin* pin = map.pinAt(cursorX, cursorY);
    doing = pin ? pin->place : "Places";
  } else {
    doing = std::string(penDown ? "Painting " : "Brush: ") + world::terrainName(static_cast<world::Terrain>(tool - 1));
  }
  canvas.textIn(boldFace(), SIDE_X, BODY_Y, Canvas::W - SIDE_X - 6, doing);

  // The brushes, with the number that picks each one.
  static world::Map sample;
  for (int t = 0; t <= world::TERRAIN_COUNT; ++t) {
    const int x = SIDE_X + t % 5 * 56;
    const int y = BODY_Y + 32 + t / 5 * 40;
    canvas.text(smallFace(), x, y + 5, std::to_string(t));
    if (t == 0) {
      world::drawPin(canvas, x + 28, y + 14, 9);
    } else {
      std::fill(&sample.tiles[0][0], &sample.tiles[0][0] + world::Map::W * world::Map::H,
                static_cast<world::Terrain>(t - 1));
      world::drawTile(canvas, sample, 5, 5, x + 15, y + 1, 26);
    }
    canvas.frame(x + 13, y - 1, 30, 30, t == tool ? 3 : 1);
  }
  const char* const HELP[] = {tool == 0 ? "Enter: open or add a place"
                              : penDown ? "Arrows paint. Enter: pen up"
                                        : "Enter: pen down, then arrows",
                              "Tab: next brush    U: undo", "G: new land    Menu: all tools", "Esc: back"};
  int y = BODY_Y + 118;
  for (const char* line : HELP) {
    canvas.text(smallFace(), SIDE_X, y, line);
    y += 24;
  }
}

void WorldApp::drawPopup(Canvas& canvas) {
  constexpr int W = 520;
  constexpr int X = (Canvas::W - W) / 2;
  const int shown = std::max(1, std::min(static_cast<int>(popup.shown.size()), popup.note.empty() ? 8 : 5));
  const int noteH = popup.note.empty() ? 0 : popup.filters ? 24 : 50;
  const int h = 38 + noteH + shown * ROW_H + 10;
  const int y = (Canvas::H - h) / 2;
  canvas.fill(X - 4, y - 4, W + 8, h + 8, false);
  canvas.frame(X, y, W, h, 3);
  canvas.textIn(boldFace(), X + 14, y + 8, W - 28, popup.title);
  int at = y + 36;
  if (noteH > 0) {
    const std::string& note = popup.filter.empty() ? popup.note : popup.filter;
    drawWrapped(canvas, popup.filters ? smallFace() : uiFace(), X + 14, at, W - 28, at + 50, note);
    at += noteH;
  }
  if (popup.shown.empty()) canvas.text(uiFace(), X + 18, at, "Nothing matches");
  const int first = firstRow(popup.selected, static_cast<int>(popup.shown.size()), shown);
  for (int i = 0; i < shown && first + i < static_cast<int>(popup.shown.size()); ++i) {
    const int row = first + i;
    drawRow(canvas, X + 10, at + i * ROW_H, W - 20, popup.options[popup.shown[row]], {}, row == popup.selected, true);
  }
}

void WorldApp::drawPrompt(Canvas& canvas) {
  constexpr int W = 560;
  constexpr int H = 118;
  constexpr int X = (Canvas::W - W) / 2;
  constexpr int Y = 60;
  canvas.fill(X - 4, Y - 4, W + 8, H + 8, false);
  canvas.frame(X, Y, W, H, 3);
  canvas.text(boldFace(), X + 14, Y + 8, prompt.title);
  canvas.frame(X + 12, Y + 38, W - 24, 40);
  const int end = canvas.text(pageFace(), X + 20, Y + 43, prompt.text);
  if (prompt.fresh) canvas.invert(X + 17, Y + 42, end - X - 14, 32);
  canvas.fill(end + 1, Y + 43, 2, 30, true);
  canvas.text(smallFace(), X + 14, Y + 88,
              prompt.fresh ? "Enter keep this name    or type your own    Esc cancel" : "Enter save    Esc cancel");
}

void WorldApp::draw(Canvas& canvas) {
  canvas.clear();
  switch (screen) {
    case Screen::Worlds:
      drawWorlds(canvas);
      break;
    case Screen::World:
      drawWorld(canvas);
      break;
    case Screen::Page:
      drawPage(canvas);
      break;
    case Screen::Map:
      drawMapScreen(canvas);
      break;
    case Screen::Links:
      drawLinks(canvas);
      break;
  }
  if (popup.open) drawPopup(canvas);
  if (prompt.open) drawPrompt(canvas);
}
