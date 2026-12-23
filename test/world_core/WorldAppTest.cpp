#include <gtest/gtest.h>

#include "../ScopedTempDir.h"
#include "DiskFiles.h"
#include "WorldApp.h"

// Drives the Terminal 002 app with keys, the way a person would.
class WorldAppTest : public ::testing::Test {
 protected:
  void key(const Key k) { app.press({k}, now += 10); }
  void ctrl(const char c) { app.press({Key::Char, c, true}, now += 10); }
  void type(const std::string& text) {
    for (const char c : text) app.press({Key::Char, c}, now += 10);
  }
  void newWorld(const std::string& name) {
    type("n");
    type(name);
    key(Key::Enter);
  }
  // Goes to a kind (1 is places) and makes a page; leaves it open.
  void newPage(const int kind, const std::string& name) {
    for (int i = 0; i < kind; ++i) key(Key::Down);
    type("n");
    type(name);
    key(Key::Enter);
  }
  std::string file(const std::string& path) {
    std::string text;
    files.read("/moss/worlds/" + path, 1 << 20, text);
    return text;
  }
  bool has(const std::string& path) { return files.exists("/moss/worlds/" + path); }

  ScopedTempDir dir;
  DiskFiles files{dir.path()};
  WorldApp app{files, 7};
  uint32_t now = 0;
};

TEST_F(WorldAppTest, TypingAPageSavesIt) {
  newWorld("Aster");
  newPage(1, "Harbor");
  type("Salt and rope.");
  key(Key::Enter);
  type("Fogg");
  key(Key::Backspace);
  key(Key::Escape);
  EXPECT_NE(file("Aster/Places/Harbor.md").find("Salt and rope.\nFog"), std::string::npos);
}

TEST_F(WorldAppTest, APauseSavesThePage) {
  newWorld("Aster");
  newPage(1, "Harbor");
  type("Salt");
  EXPECT_FALSE(app.tick(now + 100));
  EXPECT_EQ(file("Aster/Places/Harbor.md").find("Salt"), std::string::npos);
  EXPECT_TRUE(app.tick(now + 5000));
  EXPECT_NE(file("Aster/Places/Harbor.md").find("Salt"), std::string::npos);
}

TEST_F(WorldAppTest, AFailedSaveKeepsThePageOpen) {
  newWorld("Aster");
  newPage(1, "Harbor");
  type("Salt");
  files.failWrites = true;
  key(Key::Escape);  // the card is out
  files.failWrites = false;
  key(Key::Enter);  // Try again
  EXPECT_NE(file("Aster/Places/Harbor.md").find("Salt"), std::string::npos);
}

TEST_F(WorldAppTest, TwoBracketsOfferLinks) {
  newWorld("Aster");
  newPage(1, "Harbor");
  key(Key::Escape);
  key(Key::Escape);
  newPage(1, "Ada Vance");  // people come after places
  type("Lives in [[");
  type("harb");  // narrows the list
  key(Key::Enter);
  type(".");
  key(Key::Escape);
  EXPECT_NE(file("Aster/People/Ada Vance.md").find("Lives in [[Harbor]]."), std::string::npos);

  // Follow the link, write there, and come back.
  key(Key::Enter);
  key(Key::Left);
  ctrl('g');
  type("Home of Ada.");
  key(Key::Escape);
  EXPECT_NE(file("Aster/Places/Harbor.md").find("Home of Ada."), std::string::npos);
  type(" Yes");
  key(Key::Escape);
  EXPECT_NE(file("Aster/People/Ada Vance.md").find(" Yes"), std::string::npos);
}

TEST_F(WorldAppTest, RenameChangesLinksAndTheMap) {
  newWorld("Aster");
  newPage(1, "Harbor");
  key(Key::Escape);
  type("m");  // the map, waiting to place Harbor
  key(Key::Enter);
  key(Key::Escape);
  EXPECT_NE(file("Aster/map.txt").find("Harbor"), std::string::npos);
  type("r");
  type("Old Port");
  key(Key::Enter);
  EXPECT_TRUE(has("Aster/Places/Old Port.md"));
  EXPECT_FALSE(has("Aster/Places/Harbor.md"));
  EXPECT_NE(file("Aster/map.txt").find("Old Port"), std::string::npos);
}

TEST_F(WorldAppTest, TrashAsksFirst) {
  newWorld("Aster");
  newPage(1, "Harbor");
  key(Key::Escape);
  type("x");
  key(Key::Enter);  // the safe answer comes first
  EXPECT_TRUE(has("Aster/Places/Harbor.md"));
  type("x");
  key(Key::Down);
  key(Key::Enter);
  EXPECT_FALSE(has("Aster/Places/Harbor.md"));
}

TEST_F(WorldAppTest, PaintingAndUndo) {
  newWorld("Aster");
  key(Key::Enter);
  const std::string untouched = file("Aster/map.txt");
  type("6");
  key(Key::Enter);
  for (int i = 0; i < 5; ++i) key(Key::Right);
  key(Key::Enter);
  EXPECT_NE(file("Aster/map.txt"), untouched);
  type("u");
  key(Key::Escape);
  EXPECT_EQ(file("Aster/map.txt"), untouched);
}

TEST_F(WorldAppTest, ADamagedMapIsNeverOverwritten) {
  newWorld("Aster");
  files.write("/moss/worlds/Aster/map.txt", "not a map");
  type("m");
  type("g3");
  key(Key::Enter);
  key(Key::Escape);
  EXPECT_EQ(file("Aster/map.txt"), "not a map");
}

// Any key on any screen: no crash, and the picture always draws.
TEST_F(WorldAppTest, RandomKeysAreSafe) {
  world::Random random(99);
  Canvas canvas;
  for (int i = 0; i < 20000; ++i) {
    KeyPress k{static_cast<Key>(random.below(static_cast<int>(Key::Menu) + 1))};
    if (k.key == Key::Char) k = {Key::Char, static_cast<char>(' ' + random.below(95)), random.below(8) == 0};
    app.press(k, now += 300);
    app.tick(now);
    if (i % 10 == 0) app.draw(canvas);
  }
}

TEST(Editor, WrapsWordsAndMovesByLine) {
  Editor editor;
  Canvas canvas;
  editor.open("");
  for (int i = 0; i < 200; ++i) ASSERT_TRUE(editor.insert("word "));
  canvas.clear();
  editor.draw(canvas, 10, 10, 700, 240);
  const size_t end = editor.cursor();
  editor.vertical(-1);
  EXPECT_LT(editor.cursor(), end);
  editor.vertical(1);
  EXPECT_EQ(editor.cursor(), end);
  editor.vertical(-500);  // the first line, same column
  editor.vertical(-1);
  EXPECT_EQ(editor.cursor(), 0u);
  EXPECT_FALSE(editor.insert(std::string(world::MAX_PAGE, 'x')));
}

TEST(Editor, KeepsAccentsWhole) {
  Editor editor;
  editor.open("caf\xC3\xA9");
  editor.backspace();
  EXPECT_EQ(editor.text(), "caf");
}
