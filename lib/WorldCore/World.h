#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// World building core shared by the X4 Pro screens and the Terminal 002 port.
// Standard C++ only, so it also builds and runs in host tests.
//
// A world is a folder of Markdown pages, one per entry:
//   /moss/worlds/<World>/People/Ada Vance.md
//   /moss/worlds/<World>/map.txt
// The file name is the entry's name, and [[Ada Vance]] links to it.
namespace world {

enum class Kind : uint8_t { Place, Person, Faction, Creature, Item, Lore, Event };
constexpr int KIND_COUNT = 7;
constexpr size_t MAX_NAME = 48;      // bytes
constexpr size_t MAX_ENTRIES = 200;  // per kind
constexpr size_t MAX_WORLDS = 30;
constexpr size_t MAX_PAGE = 64 * 1024;

const char* folderOf(Kind kind);  // "People"; also the plural shown on screen
const char* singular(Kind kind);  // "person"

// Small deterministic random numbers, so a map can be made again from its seed.
struct Random {
  explicit Random(uint32_t seed) : state(seed ? seed : 0x9E3779B9u) {}
  uint32_t next();
  int below(int n) { return static_cast<int>(next() % static_cast<uint32_t>(n)); }
  uint32_t state;
};

// Name made safe for a FAT file name and a [[link]]; "" when nothing is left.
std::string safeName(std::string_view raw);
// FAT ignores letter case, so names do too (ASCII).
bool sameName(std::string_view a, std::string_view b);
bool nameLess(std::string_view a, std::string_view b);

// Names linked as [[Name]] or [[Name|shown text]], each once, in page order.
std::vector<std::string> linksIn(std::string_view text);
bool linksTo(std::string_view text, std::string_view name);
// Points links at `from` to `to`; returns true when something changed.
bool renameLinks(std::string& text, std::string_view from, std::string_view to);

// Year from an event page's "When: 312" line; false when there is none.
bool eventYear(std::string_view text, int& year);

// What a world is like: picks the names, some questions and the first map.
enum class Genre : uint8_t { Fantasy, SciFi };
constexpr int GENRE_COUNT = 2;
const char* genreName(Genre genre);  // "Fantasy"

const char* question(Kind kind, Genre genre, Random& rng);
std::string makeName(Kind kind, Genre genre, Random& rng);

// --- Map ---------------------------------------------------------------------

struct Pin {
  uint8_t x;
  uint8_t y;
  std::string place;
};

enum class Terrain : uint8_t {
  // Land
  Sea,
  Plains,
  Forest,
  Hills,
  Mountains,
  Desert,
  Swamp,
  River,
  Road,
  // City
  Homes,
  Towers,
  Domes,
  Works,
  Park,
  Port,
  Street,
  Rail,
};
constexpr int TERRAIN_COUNT = 17;
const char* terrainName(Terrain t);

// Two sets of brushes. Both paint on the same map, so a city can stand in a wilderness.
enum class Brushes : uint8_t { Land, City };
constexpr int BRUSH_COUNT = 9;  // in each set
Terrain brush(Brushes set, int index);
const char* brushName(Brushes set, int index);
inline Brushes brushesFor(const Genre genre) { return genre == Genre::SciFi ? Brushes::City : Brushes::Land; }

struct Map {
  static constexpr int W = 40;
  static constexpr int H = 20;
  static constexpr size_t MAX_PINS = 60;

  Terrain tiles[H][W] = {};
  std::vector<Pin> pins;

  static bool inside(int x, int y) { return x >= 0 && y >= 0 && x < W && y < H; }
  // Makes a new land or city from a seed. Pins stay where they are.
  void generate(uint32_t seed, Brushes set = Brushes::Land);
  const Pin* pinAt(int x, int y) const;
  const Pin* pinOf(std::string_view place) const;
  // Puts a place on the map, moving it if it is already there. False when the
  // tile is taken by another place or the map is full.
  bool setPin(std::string_view place, int x, int y);
  void removePin(std::string_view place);

  void generateLand(uint32_t seed);
  void generateCity(uint32_t seed);

  // One text row per map row, then one "@ x y Name" line per pin.
  std::string toText() const;
  bool fromText(std::string_view text);
};

// The one drawing call the map art needs, so both screens share it.
class Ink {
 public:
  virtual ~Ink() = default;
  virtual void fill(int x, int y, int w, int h, bool black) = 0;
};
void drawTile(Ink& ink, const Map& map, int col, int row, int x, int y, int cell);
void drawMap(Ink& ink, const Map& map, int x, int y, int cell);
void drawPin(Ink& ink, int centerX, int centerY, int radius);

}  // namespace world
