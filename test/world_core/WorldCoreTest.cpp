#include <gtest/gtest.h>

#include <algorithm>

#include "../ScopedTempDir.h"
#include "DiskFiles.h"

using world::Entry;
using world::Kind;
using world::Map;
using world::Random;
using world::Result;
using world::Terrain;

TEST(WorldNames, AreSafeForFilesAndLinks) {
  EXPECT_EQ(world::safeName("  Ada   Vance "), "Ada Vance");
  EXPECT_EQ(world::safeName("a/b\\c:d*e?f\"g<h>i|j"), "a b c d e f g h i j");
  EXPECT_EQ(world::safeName("[[Ada]]"), "Ada");
  EXPECT_EQ(world::safeName("..hidden.."), "hidden");
  EXPECT_EQ(world::safeName("../../etc"), "etc");
  EXPECT_EQ(world::safeName("???"), "");
  // A cut never splits a UTF-8 character.
  const std::string longName = std::string(world::MAX_NAME - 1, 'a') + "\xC3\xA9";
  EXPECT_EQ(world::safeName(longName), std::string(world::MAX_NAME - 1, 'a'));
}

TEST(WorldLinks, AreFoundOnce) {
  const auto links =
      world::linksIn("Met [[Ada Vance]] and [[ada vance|her]] in [[Port Mere|the port]]. [[]] [[no\nlink]]");
  ASSERT_EQ(links.size(), 2u);
  EXPECT_EQ(links[0], "Ada Vance");
  EXPECT_EQ(links[1], "Port Mere");
  EXPECT_EQ(world::linksIn("[[open [[Ada]]"), std::vector<std::string>{"Ada"});
  EXPECT_TRUE(world::linksIn("[[never closed").empty());
}

TEST(WorldLinks, RenameKeepsShownText) {
  std::string text = "[[Ada]] and [[ada|her]] and [[Adam]].";
  EXPECT_TRUE(world::renameLinks(text, "Ada", "Ada Vance"));
  EXPECT_EQ(text, "[[Ada Vance]] and [[Ada Vance|her]] and [[Adam]].");
  EXPECT_FALSE(world::renameLinks(text, "Nobody", "X"));
}

TEST(WorldEvents, ReadYears) {
  int year = 0;
  EXPECT_TRUE(world::eventYear("# The Frost\n\nWhen: 312\n", year));
  EXPECT_EQ(year, 312);
  EXPECT_TRUE(world::eventYear("when:-40 before the city", year));
  EXPECT_EQ(year, -40);
  EXPECT_FALSE(world::eventYear("When: \n", year));
  EXPECT_FALSE(world::eventYear("When: long ago", year));
  EXPECT_FALSE(world::eventYear("", year));
}

TEST(WorldNames, MadeNamesAreUsable) {
  Random rng(7);
  for (int i = 0; i < 2000; ++i) {
    const auto name = world::makeName(static_cast<Kind>(i % world::KIND_COUNT),
                                      static_cast<world::Genre>(i / world::KIND_COUNT % 2), rng);
    ASSERT_FALSE(name.empty());
    ASSERT_EQ(name, world::safeName(name));
  }
}

TEST(WorldMap, EverySeedMakesLandAndSea) {
  int withRiver = 0;
  for (uint32_t seed = 1; seed <= 300; ++seed) {
    Map map;
    map.generate(seed);
    int count[world::TERRAIN_COUNT] = {};
    for (const auto& row : map.tiles) {
      for (const Terrain t : row) ++count[static_cast<int>(t)];
    }
    ASSERT_GT(count[static_cast<int>(Terrain::Sea)], 200) << seed;
    ASSERT_LT(count[static_cast<int>(Terrain::Sea)], 500) << seed;
    ASSERT_GT(count[static_cast<int>(Terrain::Mountains)], 10) << seed;
    withRiver += count[static_cast<int>(Terrain::River)] > 0;
  }
  EXPECT_GT(withRiver, 200);
}

TEST(WorldMap, EverySeedMakesACity) {
  for (uint32_t seed = 1; seed <= 300; ++seed) {
    Map map;
    map.generate(seed, world::Brushes::City);
    int count[world::TERRAIN_COUNT] = {};
    for (const auto& row : map.tiles) {
      for (const Terrain t : row) ++count[static_cast<int>(t)];
    }
    for (const Terrain t : {Terrain::Sea, Terrain::Homes, Terrain::Towers, Terrain::Street, Terrain::Rail}) {
      ASSERT_GT(count[static_cast<int>(t)], 5) << seed << " " << world::terrainName(t);
    }
    Map copy;
    ASSERT_TRUE(copy.fromText(map.toText()));
    ASSERT_EQ(copy.toText(), map.toText());
  }
}

TEST(WorldMap, EveryTerrainHasABrushAndItsOwnCode) {
  bool painted[world::TERRAIN_COUNT] = {};
  for (int i = 0; i < world::BRUSH_COUNT; ++i) {
    painted[static_cast<int>(world::brush(world::Brushes::Land, i))] = true;
    painted[static_cast<int>(world::brush(world::Brushes::City, i))] = true;
  }
  Map map;
  for (int i = 0; i < world::TERRAIN_COUNT; ++i) {
    EXPECT_TRUE(painted[i]) << i;
    map.tiles[0][i] = static_cast<Terrain>(i);
  }
  Map copy;
  ASSERT_TRUE(copy.fromText(map.toText()));
  for (int i = 0; i < world::TERRAIN_COUNT; ++i) EXPECT_EQ(copy.tiles[0][i], map.tiles[0][i]);
}

TEST(WorldMap, TextRoundTrip) {
  Map map;
  map.generate(42);
  EXPECT_TRUE(map.setPin("Port Mere", 3, 4));
  EXPECT_TRUE(map.setPin("Port Mere", 39, 19));  // moves
  EXPECT_FALSE(map.setPin("Other", 39, 19));     // taken
  EXPECT_FALSE(map.setPin("Off", 40, 0));
  ASSERT_EQ(map.pins.size(), 1u);
  Map copy;
  ASSERT_TRUE(copy.fromText(map.toText()));
  EXPECT_EQ(copy.toText(), map.toText());
  EXPECT_EQ(copy.pins[0].place, "Port Mere");
  // A map edited on Windows still opens; a damaged one is refused and changes nothing.
  std::string dos;
  for (const char c : map.toText()) dos += c == '\n' ? std::string("\r\n") : std::string(1, c);
  ASSERT_TRUE(copy.fromText(dos));
  EXPECT_EQ(copy.toText(), map.toText());
  EXPECT_FALSE(copy.fromText("~~~\n"));
  EXPECT_EQ(copy.toText(), map.toText());
}

class WorldStoreTest : public ::testing::Test {
 protected:
  WorldStoreTest() : files(temp.path()), store(files) {
    std::string name;
    EXPECT_EQ(store.createWorld("Hollowmere", name), Result::Ok);
  }
  Entry make(const Kind kind, const char* name, const std::string& body = {}) {
    Entry e;
    EXPECT_EQ(store.create(W, kind, name, nullptr, e), Result::Ok);
    if (!body.empty()) {
      EXPECT_EQ(store.append(W, e, body), Result::Ok);
    }
    return e;
  }
  const std::string W = "Hollowmere";
  ScopedTempDir temp;
  DiskFiles files;
  world::Store store;
};

TEST_F(WorldStoreTest, WorldsAreListedAndUnique) {
  std::string name;
  EXPECT_EQ(store.createWorld("Hollowmere", name), Result::Exists);
  EXPECT_EQ(store.createWorld("///", name), Result::BadName);
  EXPECT_EQ(store.createWorld("ash", name), Result::Ok);
  EXPECT_EQ(store.worlds(), (std::vector<std::string>{"ash", "Hollowmere"}));
  EXPECT_EQ(store.renameWorld("ash", "Ashfall"), Result::Ok);
  EXPECT_EQ(store.trashWorld("Ashfall"), Result::Ok);
  EXPECT_EQ(store.worlds(), std::vector<std::string>{"Hollowmere"});
}

TEST_F(WorldStoreTest, GenreIsKept) {
  std::string name;
  ASSERT_EQ(store.createWorld("Orbit", name), Result::Ok);
  EXPECT_EQ(store.genre(name), world::Genre::Fantasy);
  EXPECT_TRUE(store.setGenre(name, world::Genre::SciFi));
  EXPECT_EQ(store.genre(name), world::Genre::SciFi);
  EXPECT_TRUE(store.setGenre(name, world::Genre::Fantasy));
  EXPECT_EQ(store.genre(name), world::Genre::Fantasy);
}

TEST_F(WorldStoreTest, NamesAreUniqueAcrossKinds) {
  make(Kind::Person, "Ada");
  Entry e;
  EXPECT_EQ(store.create(W, Kind::Place, "ADA", nullptr, e), Result::Exists);
  int counts[world::KIND_COUNT];
  store.counts(W, counts);
  EXPECT_EQ(counts[static_cast<int>(Kind::Person)], 1);
  EXPECT_EQ(counts[static_cast<int>(Kind::Place)], 0);
}

TEST_F(WorldStoreTest, LinksWorkBothWays) {
  const auto port = make(Kind::Place, "Port Mere");
  const auto ada = make(Kind::Person, "Ada", "Born in [[port mere]]. Knows [[Nobody Yet]].");
  const auto out = store.linkedFrom(W, ada);
  ASSERT_EQ(out.size(), 1u);
  EXPECT_EQ(out[0].name, "Port Mere");
  EXPECT_EQ(out[0].kind, Kind::Place);
  const auto in = store.linkingTo(W, port);
  ASSERT_EQ(in.size(), 1u);
  EXPECT_EQ(in[0].name, "Ada");
}

TEST_F(WorldStoreTest, RenameUpdatesPagesHeadingAndPin) {
  auto port = make(Kind::Place, "Port Mere", "The harbour of [[Port Mere]].");
  const auto ada = make(Kind::Person, "Ada", "Born in [[Port Mere|the port]].");
  Map map;
  map.generate(1);
  ASSERT_TRUE(map.setPin("Port Mere", 5, 5));
  ASSERT_TRUE(store.saveMap(W, map));

  ASSERT_EQ(store.rename(W, port, "Saltgate"), Result::Ok);
  std::string text;
  ASSERT_TRUE(store.readPage(W, port, text));
  EXPECT_EQ(text, "# Saltgate\n\nThe harbour of [[Saltgate]].");
  ASSERT_TRUE(store.readPage(W, ada, text));
  EXPECT_NE(text.find("[[Saltgate|the port]]"), std::string::npos);
  Map loaded;
  ASSERT_EQ(store.loadMap(W, loaded), world::MapState::Ready);
  EXPECT_NE(loaded.pinOf("Saltgate"), nullptr);
  Entry gone;
  EXPECT_FALSE(store.find(W, "Port Mere", gone));
  EXPECT_EQ(store.rename(W, port, "Ada"), Result::Exists);
}

TEST_F(WorldStoreTest, TrashKeepsEveryCopy) {
  const auto a = make(Kind::Place, "Port", "one");
  Map map;
  ASSERT_TRUE(map.setPin("Port", 1, 1));
  ASSERT_TRUE(store.saveMap(W, map));
  EXPECT_EQ(store.trash(W, a), Result::Ok);
  ASSERT_EQ(store.loadMap(W, map), world::MapState::Ready);
  EXPECT_TRUE(map.pins.empty());
  const auto b = make(Kind::Place, "Port", "two");
  EXPECT_EQ(store.trash(W, b), Result::Ok);
  EXPECT_TRUE(files.exists("/moss/worlds/.trash/Port.md"));
  EXPECT_TRUE(files.exists("/moss/worlds/.trash/Port 2.md"));
}

TEST_F(WorldStoreTest, EventsSortByYear) {
  make(Kind::Event, "Someday");
  auto late = make(Kind::Event, "Late");
  auto early = make(Kind::Event, "Early");
  ASSERT_TRUE(store.writePage(W, late, "# Late\n\nWhen: 312\n"));
  ASSERT_TRUE(store.writePage(W, early, "# Early\n\nWhen: -5\n"));
  const auto events = store.entries(W, Kind::Event);
  ASSERT_EQ(events.size(), 3u);
  EXPECT_EQ(events[0].name, "Early");
  EXPECT_EQ(events[1].name, "Late");
  EXPECT_FALSE(events[2].dated);
}

TEST_F(WorldStoreTest, FailedAndOversizedPagesAreNotLost) {
  const auto ada = make(Kind::Person, "Ada", "Keep me");
  files.failWrites = true;
  EXPECT_EQ(store.append(W, ada, "new"), Result::IoError);
  files.failWrites = false;
  std::string text;
  ASSERT_TRUE(store.readPage(W, ada, text));
  EXPECT_NE(text.find("Keep me"), std::string::npos);
  ASSERT_TRUE(store.writePage(W, ada, std::string(world::MAX_PAGE + 1, 'x')));
  EXPECT_FALSE(store.readPage(W, ada, text));
  EXPECT_EQ(store.append(W, ada, "new"), Result::IoError);
  EXPECT_EQ(files.size(store.pathOf(W, ada.kind, ada.name)), world::MAX_PAGE + 1);
}

TEST_F(WorldStoreTest, ASaveThatLostPowerComesBack) {
  const auto ada = make(Kind::Person, "Ada", "Keep me");
  Map map;
  ASSERT_TRUE(map.setPin("Port", 3, 4));
  ASSERT_TRUE(store.saveMap(W, map));
  const std::string page = store.pathOf(W, ada.kind, ada.name);
  const std::string mapFile = std::string("/moss/worlds/") + W + "/map.txt";
  ASSERT_TRUE(files.move(page, page + ".bak"));
  ASSERT_TRUE(files.move(mapFile, mapFile + ".bak"));

  Entry taken;
  EXPECT_EQ(store.create(W, Kind::Person, "Ada", nullptr, taken), Result::Exists);
  std::string text;
  ASSERT_TRUE(store.readPage(W, ada, text));
  EXPECT_NE(text.find("Keep me"), std::string::npos);
  Map loaded;
  ASSERT_EQ(store.loadMap(W, loaded), world::MapState::Ready);
  EXPECT_NE(loaded.pinOf("Port"), nullptr);
}

TEST_F(WorldStoreTest, AnOldBackupDoesNotBringAPageBack) {
  auto ada = make(Kind::Person, "Ada", "New text");
  ASSERT_TRUE(files.write(store.pathOf(W, ada.kind, ada.name) + ".bak", "Old text"));
  EXPECT_EQ(store.entries(W, Kind::Person).size(), 1u);
  ASSERT_EQ(store.rename(W, ada, "Bea"), Result::Ok);
  const auto people = store.entries(W, Kind::Person);
  ASSERT_EQ(people.size(), 1u);
  EXPECT_EQ(people[0].name, "Bea");
}

TEST_F(WorldStoreTest, MapStateTellsMissingFromUnreadable) {
  Map map;
  EXPECT_EQ(store.loadMap(W, map), world::MapState::Missing);
  EXPECT_EQ(store.loadMap("No such world", map), world::MapState::Unreadable);
  ASSERT_TRUE(files.write(std::string("/moss/worlds/") + W + "/map.txt", "junk"));
  EXPECT_EQ(store.loadMap(W, map), world::MapState::Unreadable);
}

TEST_F(WorldStoreTest, CaseOnlyRenameWorksOnFat) {
  files.fatNames = true;
  auto ada = make(Kind::Person, "ada", "Keep me");
  ASSERT_EQ(store.rename(W, ada, "Ada"), Result::Ok);
  std::string text;
  ASSERT_TRUE(store.readPage(W, ada, text));
  EXPECT_NE(text.find("Keep me"), std::string::npos);
  EXPECT_EQ(store.entries(W, Kind::Person)[0].name, "Ada");
}
