#pragma once

#include "World.h"

namespace world {

// The few file calls the store needs. Each device supplies its own.
class Files {
 public:
  virtual ~Files() = default;
  // Adds the names in `dir` (folders or files) to `out`. A missing folder is empty.
  virtual void list(const std::string& dir, bool folders, std::vector<std::string>& out) = 0;
  virtual bool exists(const std::string& path) = 0;
  // Reads up to `cap` bytes. False when the file is missing or unreadable.
  virtual bool read(const std::string& path, size_t cap, std::string& out) = 0;
  // Bytes in the file; 0 when missing.
  virtual size_t size(const std::string& path) = 0;
  // Must replace the file whole: write `path`.tmp, move the old file to
  // `path`.bak, move the new one in, then delete the .bak. With power lost
  // halfway only the .bak is left, and the store brings it back. Every device
  // uses these names, because a card moves between them.
  virtual bool write(const std::string& path, const std::string& text) = 0;
  virtual bool makeDir(const std::string& path) = 0;
  virtual bool move(const std::string& from, const std::string& to) = 0;
};

struct Entry {
  Kind kind;
  std::string name;
  int year = 0;  // events only
  bool dated = false;
};

// Partly: renamed, but some pages could not be opened or saved to update their links.
enum class Result : uint8_t { Ok, BadName, Exists, Full, IoError, Partly };
// Unreadable also covers a card that is out: only draw a new map when it is Missing.
enum class MapState : uint8_t { Ready, Missing, Unreadable };
const char* messageFor(Result result);  // "" for Ok

class Store {
 public:
  explicit Store(Files& files) : files(files) {}

  std::vector<std::string> worlds();
  Result createWorld(std::string_view rawName, std::string& name);
  // Kept in the world's world.txt; a world without one is fantasy.
  Genre genre(const std::string& world);
  bool setGenre(const std::string& world, Genre genre);
  Result renameWorld(const std::string& from, std::string_view rawName);
  // Deleting moves things to /moss/worlds/.trash, so a computer can restore them.
  Result trashWorld(const std::string& name);

  // By name; events by year, with undated ones last.
  std::vector<Entry> entries(const std::string& world, Kind kind);
  void counts(const std::string& world, int (&out)[KIND_COUNT]);
  bool find(const std::string& world, std::string_view name, Entry& out);
  std::string pathOf(const std::string& world, Kind kind, const std::string& name) const;

  // `firstQuestion` may be null. Names are unique in a world, whatever the kind.
  Result create(const std::string& world, Kind kind, std::string_view rawName, const char* firstQuestion, Entry& out);
  // Also updates the [[links]] in every page, and the map pin.
  Result rename(const std::string& world, Entry& entry, std::string_view rawName);
  Result trash(const std::string& world, const Entry& entry);
  bool readPage(const std::string& world, const Entry& entry, std::string& text);
  bool writePage(const std::string& world, const Entry& entry, const std::string& text);
  // Adds a block of text at the end of a page, after an empty line.
  Result append(const std::string& world, const Entry& entry, const std::string& block);

  // Pages this one links to (missing ones are left out), and pages that link here.
  std::vector<Entry> linkedFrom(const std::string& world, const Entry& entry);
  std::vector<Entry> linkingTo(const std::string& world, const Entry& entry);

  // `map` changes only when the result is Ready.
  MapState loadMap(const std::string& world, Map& map);
  bool saveMap(const std::string& world, const Map& map);

 private:
  std::vector<std::string> pageNames(const std::string& world, Kind kind);
  // Moves even when only upper and lower case differ, which FAT sees as the same name.
  bool moveTo(const std::string& dir, const std::string& from, const std::string& to, const char* ending);
  // An old copy left beside a page would come back once the page is renamed or gone.
  void dropBackup(const std::string& path, const std::string& name);
  Result moveToTrash(const std::string& path, const std::string& name, const char* ending);
  Files& files;
};

}  // namespace world
