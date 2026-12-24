#include "WorldStore.h"

#include <algorithm>

namespace world {

namespace {
const std::string ROOT = "/moss/worlds";
const std::string TRASH = ROOT + "/.trash";
constexpr const char* ENDING = ".md";
constexpr size_t ENDING_LEN = 3;
constexpr const char* BACKUP = ".bak";
constexpr size_t BACKUP_LEN = 4;

std::string mapPath(const std::string& world) { return ROOT + "/" + world + "/map.txt"; }
}  // namespace

const char* messageFor(const Result result) {
  switch (result) {
    case Result::Ok:
      return "";
    case Result::BadName:
      return "That name has no usable letters.";
    case Result::Exists:
      return "That name is already used here.";
    case Result::Full:
      return "There is no room for more.";
    case Result::IoError:
      return "Could not save. Check the SD card.";
    case Result::Partly:
      return "Renamed, but some links could not be updated.";
  }
  return "";
}

std::vector<std::string> Store::worlds() {
  std::vector<std::string> found;
  files.list(ROOT, true, found);
  std::vector<std::string> out;
  for (auto& name : found) {
    if (!name.empty() && name[0] != '.') out.push_back(std::move(name));
  }
  std::sort(out.begin(), out.end(), nameLess);
  return out;
}

Result Store::createWorld(const std::string_view rawName, std::string& name) {
  name = safeName(rawName);
  if (name.empty()) return Result::BadName;
  const std::string dir = ROOT + "/" + name;
  if (files.exists(dir)) return Result::Exists;
  if (worlds().size() >= MAX_WORLDS) return Result::Full;
  return files.makeDir(dir) ? Result::Ok : Result::IoError;
}

Genre Store::genre(const std::string& world) {
  const std::string path = ROOT + "/" + world + "/world.txt";
  std::string text;
  if (!files.read(path, 256, text) && !files.read(path + BACKUP, 256, text)) return Genre::Fantasy;
  return text.find(genreName(Genre::SciFi)) != std::string::npos ? Genre::SciFi : Genre::Fantasy;
}

bool Store::setGenre(const std::string& world, const Genre genre) {
  return files.write(ROOT + "/" + world + "/world.txt", std::string("Genre: ") + genreName(genre) + "\n");
}

Result Store::renameWorld(const std::string& from, const std::string_view rawName) {
  const std::string name = safeName(rawName);
  if (name.empty()) return Result::BadName;
  if (name == from) return Result::Ok;
  if (!sameName(name, from) && files.exists(ROOT + "/" + name)) return Result::Exists;
  return moveTo(ROOT, from, name, "") ? Result::Ok : Result::IoError;
}

bool Store::moveTo(const std::string& dir, const std::string& from, const std::string& to, const char* ending) {
  const std::string source = dir + "/" + from + ending;
  const std::string target = dir + "/" + to + ending;
  if (!sameName(from, to)) return files.move(source, target);
  const std::string between = dir + "/" + from + " (renaming)" + ending;
  if (files.exists(between) || !files.move(source, between)) return false;
  if (files.move(between, target)) return true;
  files.move(between, source);
  return false;
}

void Store::dropBackup(const std::string& path, const std::string& name) {
  const std::string backup = path + BACKUP;
  if (files.exists(backup)) moveToTrash(backup, name, ".md.old");
}

Result Store::moveToTrash(const std::string& path, const std::string& name, const char* ending) {
  if (!files.makeDir(TRASH)) return Result::IoError;
  std::string target = TRASH + "/" + name + ending;
  for (int n = 2; files.exists(target); ++n) {
    if (n > 999) return Result::Full;
    target = TRASH + "/" + name + " " + std::to_string(n) + ending;
  }
  return files.move(path, target) ? Result::Ok : Result::IoError;
}

Result Store::trashWorld(const std::string& name) { return moveToTrash(ROOT + "/" + name, name, ""); }

std::string Store::pathOf(const std::string& world, const Kind kind, const std::string& name) const {
  return ROOT + "/" + world + "/" + folderOf(kind) + "/" + name + ENDING;
}

std::vector<std::string> Store::pageNames(const std::string& world, const Kind kind) {
  std::vector<std::string> found;
  const std::string dir = ROOT + "/" + world + "/" + folderOf(kind);
  files.list(dir, false, found);
  std::vector<std::string> out;
  for (auto& file : found) {
    // A save that lost power halfway left only the old copy.
    if (file.size() > BACKUP_LEN && file.compare(file.size() - BACKUP_LEN, BACKUP_LEN, BACKUP) == 0) {
      const std::string page = file.substr(0, file.size() - BACKUP_LEN);
      if (files.exists(dir + "/" + page) || !files.move(dir + "/" + file, dir + "/" + page)) continue;
      file = page;
    }
    if (file.size() <= ENDING_LEN || file[0] == '.') continue;
    if (!sameName(std::string_view(file).substr(file.size() - ENDING_LEN), ENDING)) continue;
    file.resize(file.size() - ENDING_LEN);
    out.push_back(std::move(file));
    if (out.size() >= MAX_ENTRIES) break;
  }
  return out;
}

std::vector<Entry> Store::entries(const std::string& world, const Kind kind) {
  std::vector<Entry> out;
  auto names = pageNames(world, kind);
  out.reserve(names.size());
  for (auto& name : names) {
    Entry e{kind, std::move(name)};
    if (kind == Kind::Event) {
      std::string head;
      if (files.read(pathOf(world, kind, e.name), 512, head)) e.dated = eventYear(head, e.year);
    }
    out.push_back(std::move(e));
  }
  std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) {
    if (a.dated != b.dated) return a.dated;
    if (a.dated && a.year != b.year) return a.year < b.year;
    return nameLess(a.name, b.name);
  });
  return out;
}

void Store::counts(const std::string& world, int (&out)[KIND_COUNT]) {
  for (int k = 0; k < KIND_COUNT; ++k) out[k] = static_cast<int>(pageNames(world, static_cast<Kind>(k)).size());
}

bool Store::find(const std::string& world, const std::string_view name, Entry& out) {
  for (int k = 0; k < KIND_COUNT; ++k) {
    const Kind kind = static_cast<Kind>(k);
    for (auto& candidate : pageNames(world, kind)) {
      if (!sameName(candidate, name)) continue;
      out = Entry{kind, std::move(candidate)};
      return true;
    }
  }
  return false;
}

Result Store::create(const std::string& world, const Kind kind, const std::string_view rawName,
                     const char* firstQuestion, Entry& out) {
  const std::string name = safeName(rawName);
  if (name.empty()) return Result::BadName;
  Entry other;
  if (find(world, name, other)) return Result::Exists;
  // The card may see two names as one where sameName() does not, such as É and é.
  if (files.exists(pathOf(world, kind, name))) return Result::Exists;
  if (pageNames(world, kind).size() >= MAX_ENTRIES) return Result::Full;
  if (!files.makeDir(ROOT + "/" + world + "/" + folderOf(kind))) return Result::IoError;
  std::string text = "# " + name + "\n\n";
  if (kind == Kind::Event) text += "When: \n\n";
  if (firstQuestion) text += std::string("> ") + firstQuestion + "\n\n";
  out = Entry{kind, name};
  return files.write(pathOf(world, kind, name), text) ? Result::Ok : Result::IoError;
}

Result Store::rename(const std::string& world, Entry& entry, const std::string_view rawName) {
  const std::string name = safeName(rawName);
  if (name.empty()) return Result::BadName;
  if (name == entry.name) return Result::Ok;
  Entry other;
  if (!sameName(name, entry.name) && (find(world, name, other) || files.exists(pathOf(world, entry.kind, name)))) {
    return Result::Exists;
  }
  dropBackup(pathOf(world, entry.kind, entry.name), entry.name);
  if (!moveTo(ROOT + "/" + world + "/" + folderOf(entry.kind), entry.name, name, ENDING)) return Result::IoError;
  const std::string old = entry.name;
  entry.name = name;

  bool saved = true;
  for (int k = 0; k < KIND_COUNT; ++k) {
    const Kind kind = static_cast<Kind>(k);
    for (const auto& page : pageNames(world, kind)) {
      const Entry e{kind, page};
      std::string text;
      if (!readPage(world, e, text)) {
        saved = false;
        continue;
      }
      bool changed = renameLinks(text, old, name);
      // The page's own heading follows its name, unless it was changed by hand.
      const std::string heading = "# " + old;
      if (kind == entry.kind && page == name && text.compare(0, heading.size(), heading) == 0 &&
          (text.size() == heading.size() || text[heading.size()] == '\n')) {
        text.replace(2, old.size(), name);
        changed = true;
      }
      if (changed && (text.size() > MAX_PAGE || !writePage(world, e, text))) saved = false;
    }
  }
  if (entry.kind == Kind::Place) {
    Map map;
    const MapState state = loadMap(world, map);
    if (state == MapState::Unreadable) saved = false;
    if (state == MapState::Ready) {
      for (auto& pin : map.pins) {
        if (!sameName(pin.place, old)) continue;
        pin.place = name;
        if (!saveMap(world, map)) saved = false;
        break;
      }
    }
  }
  return saved ? Result::Ok : Result::Partly;
}

Result Store::trash(const std::string& world, const Entry& entry) {
  dropBackup(pathOf(world, entry.kind, entry.name), entry.name);
  const Result moved = moveToTrash(pathOf(world, entry.kind, entry.name), entry.name, ENDING);
  if (moved != Result::Ok || entry.kind != Kind::Place) return moved;
  Map map;
  if (loadMap(world, map) != MapState::Ready || !map.pinOf(entry.name)) return Result::Ok;
  map.removePin(entry.name);
  return saveMap(world, map) ? Result::Ok : Result::IoError;
}

// A page over the limit is not opened at all: saving a cut copy would lose the rest.
bool Store::readPage(const std::string& world, const Entry& entry, std::string& text) {
  const std::string path = pathOf(world, entry.kind, entry.name);
  return files.size(path) <= MAX_PAGE && files.read(path, MAX_PAGE, text);
}

bool Store::writePage(const std::string& world, const Entry& entry, const std::string& text) {
  return files.write(pathOf(world, entry.kind, entry.name), text);
}

Result Store::append(const std::string& world, const Entry& entry, const std::string& block) {
  std::string text;
  if (!readPage(world, entry, text)) return Result::IoError;
  if (text.size() + block.size() + 4 > MAX_PAGE) return Result::Full;
  while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
  if (!text.empty()) text += "\n\n";
  text += block;
  return writePage(world, entry, text) ? Result::Ok : Result::IoError;
}

std::vector<Entry> Store::linkedFrom(const std::string& world, const Entry& entry) {
  std::vector<Entry> out;
  std::string text;
  if (!readPage(world, entry, text)) return out;
  for (const auto& name : linksIn(text)) {
    Entry e;
    if (!sameName(name, entry.name) && find(world, name, e)) out.push_back(std::move(e));
  }
  return out;
}

std::vector<Entry> Store::linkingTo(const std::string& world, const Entry& entry) {
  std::vector<Entry> out;
  std::string text;
  for (int k = 0; k < KIND_COUNT; ++k) {
    const Kind kind = static_cast<Kind>(k);
    for (auto& page : pageNames(world, kind)) {
      if (kind == entry.kind && sameName(page, entry.name)) continue;
      Entry e{kind, std::move(page)};
      if (readPage(world, e, text) && linksTo(text, entry.name)) out.push_back(std::move(e));
    }
  }
  return out;
}

MapState Store::loadMap(const std::string& world, Map& map) {
  const std::string path = mapPath(world);
  if (!files.exists(path)) {
    if (!files.exists(ROOT + "/" + world)) return MapState::Unreadable;
    if (!files.exists(path + BACKUP)) return MapState::Missing;
    if (!files.move(path + BACKUP, path)) return MapState::Unreadable;
  }
  std::string text;
  Map loaded;
  if (!files.read(path, 8192, text) || !loaded.fromText(text)) return MapState::Unreadable;
  map = std::move(loaded);
  return MapState::Ready;
}

bool Store::saveMap(const std::string& world, const Map& map) { return files.write(mapPath(world), map.toText()); }

}  // namespace world
