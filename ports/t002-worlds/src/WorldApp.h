#pragma once

#include <WorldStore.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "Canvas.h"
#include "Editor.h"

enum class Key : uint8_t {
  Char,
  Enter,
  Backspace,
  Tab,
  Escape,
  Delete,
  Left,
  Right,
  Up,
  Down,
  Home,
  End,
  PageUp,
  PageDown,
  Next,  // knob or wheel turned one step
  Previous,
  Menu
};

struct KeyPress {
  Key key;
  char ch = 0;
  bool ctrl = false;
};

// World building for a 792 x 272 screen with a keyboard and a knob. Knows no
// hardware: main.cpp feeds it keys and shows what it draws.
class WorldApp {
 public:
  WorldApp(world::Files& files, uint32_t seed);

  void press(const KeyPress& key, uint32_t nowMs);
  // Saves a page after a pause in typing. Returns true when the screen changed.
  bool tick(uint32_t nowMs);
  // Saves anything not yet on the card; for sleep or a dead battery.
  bool saveNow();
  void draw(Canvas& canvas);
  // True once after a change of screen, when a slower clean refresh is welcome.
  bool takeScreenChanged();

  void setBattery(int percent) { battery = percent; }
  void setKeyboard(std::string text) { keyboard = std::move(text); }
  // For main.cpp: a question that is not about a world (which keyboard to use).
  void ask(std::string title, std::string note, std::vector<std::string> options, std::function<void(int)> done,
           bool filters = false);
  void dismiss() { popup.open = false; }
  bool asking() const { return popup.open; }
  void say(std::string text) { status = std::move(text); }
  bool typing() const { return screen == Screen::Page && !popup.open && !prompt.open; }

 private:
  enum class Screen : uint8_t { Worlds, World, Page, Map, Links };

  struct Popup {
    bool open = false;
    bool filters = false;  // typing narrows the list
    std::string title;
    std::string note;
    std::string filter;
    std::vector<std::string> options;
    std::vector<int> shown;  // options that match the filter
    int selected = 0;
    std::function<void(int)> done;
  };
  struct Prompt {
    bool open = false;
    std::string title;
    std::string text;
    bool fresh = false;  // the suggestion goes away when you type
    std::function<void(const std::string&)> done;
  };

  void askText(std::string title, std::string text, std::function<void(const std::string&)> done);
  void filterPopup();
  void go(Screen next);
  void say(world::Result result, const char* done);

  void popupKey(const KeyPress& key);
  void promptKey(const KeyPress& key);
  void worldsKey(const KeyPress& key);
  void worldKey(const KeyPress& key);
  void pageKey(const KeyPress& key);
  void mapKey(const KeyPress& key);
  void linksKey(const KeyPress& key);

  // Worlds
  void loadWorlds(const std::string& select = {});
  void newWorld();
  void openWorld(const std::string& name);
  void worldMenu();

  // One world
  void loadKind(const std::string& select = {});
  void loadPreview();
  void moveKind(int step);
  void moveEntry(int step);
  void newEntry(std::string suggestion, const char* question = nullptr);
  void renameEntry();
  void trashEntry();
  void surprise();
  void entryMenu();
  const world::Entry* current() const;
  world::Kind kind() const { return static_cast<world::Kind>(kindRow - 1); }

  // A page
  void openPage(const world::Entry& entry);
  bool savePage();
  void leavePage();
  void insertText(const std::string& text);
  void insertQuestion();
  void insertLink(bool bracketsTyped);
  void followLink();
  void pageMenu();

  // Links
  void openLinks(const world::Entry& entry);

  // Map
  void readMap();
  void openMap(const std::string& place = {});
  void saveMap();
  void moveCursor(int dx, int dy);
  void pickTool(int next);
  void useTool();
  void paint();
  void undo();
  void newLand();
  void newPlaceHere();
  void pinHere(const std::string& place);
  void mapMenu();

  void drawBar(Canvas& canvas, const std::string& title, const std::string& hint);
  void drawWorlds(Canvas& canvas);
  void drawWorld(Canvas& canvas);
  void drawPage(Canvas& canvas);
  void drawMapScreen(Canvas& canvas);
  void drawLinks(Canvas& canvas);
  void drawPopup(Canvas& canvas);
  void drawPrompt(Canvas& canvas);

  world::Store store;
  world::Random random;
  Screen screen = Screen::Worlds;
  bool screenChanged = true;
  Popup popup;
  Prompt prompt;
  std::string status;
  std::string keyboard;
  int battery = -1;

  std::vector<std::string> worlds;
  int worldRow = 0;

  std::string name;  // the open world
  int kindRow = 0;   // 0 is the map
  bool inEntries = false;
  int counts[world::KIND_COUNT] = {};
  std::vector<world::Entry> entries;
  int entryRow = 0;
  std::string preview;

  world::Entry page{};
  std::vector<world::Entry> pagesBefore;  // pages to go back to after following links
  Screen pageFrom = Screen::World;
  Editor editor;
  bool dirty = false;
  bool failed = false;  // the last save did not work
  uint32_t lastTyped = 0;

  world::Entry linksOf{};
  std::vector<world::Entry> links;
  size_t outgoing = 0;
  int linkRow = 0;

  world::Map map;
  bool mapReady = false;
  bool mapDamaged = false;  // map.txt could not be read: never overwrite it
  bool strokeStart = false;
  world::Terrain before[world::Map::H][world::Map::W] = {};
  bool canUndo = false;
  int tool = 0;  // 0 places, 1 to 9 a terrain
  bool penDown = false;
  bool mapDirty = false;
  int cursorX = world::Map::W / 2;
  int cursorY = world::Map::H / 2;
  std::string placing;
};
