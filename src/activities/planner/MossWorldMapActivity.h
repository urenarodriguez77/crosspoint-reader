#pragma once

#include <WorldStore.h>

#include <string>
#include <vector>

#include "activities/Activity.h"
#include "components/OptionPopup.h"

// The world map: 40 x 20 tiles to paint with a finger, and pins that open
// place pages. Tools sit in a row under the map.
class MossWorldMapActivity final : public Activity {
 public:
  // With a place, the map opens on its pin, or waits for a tap to put it down.
  MossWorldMapActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string worldName,
                       std::string place = {});

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool takesBluetoothTyping() const override { return true; }
  bool ownsTouchStroke() const override { return stroking; }

 private:
  // Tool numbers: 0 is the pin, 1 to 9 paint a terrain, then two one-shot buttons.
  static constexpr int TOOL_PIN = 0;
  static constexpr int TOOL_UNDO = world::TERRAIN_COUNT + 1;
  static constexpr int TOOL_NEW = world::TERRAIN_COUNT + 2;
  static constexpr int TOOL_COUNT = world::TERRAIN_COUNT + 3;

  struct Layout {
    int cell;
    int mapX;
    int mapY;
    int toolX;
    int toolY;
    int toolW;
    int toolH;
  };
  Layout layout() const;
  bool tileAt(int x, int y, int& col, int& row) const;

  bool handleKeys();
  void pickTool(int tool);
  void useTool(int col, int row);
  void beginStroke();
  void paintTo(int col, int row);
  // False when the change could not be saved.
  bool endStroke();
  bool save();
  void saveAndSay(std::string done);
  void undo();
  void askNewLand();
  void newLand();
  void choosePlace(int col, int row);
  void newPlace(int col, int row);
  void openPinMenu(const std::string& place);
  void putPin(const std::string& place, int col, int row);
  void openPage(const std::string& place);
  void setStatus(std::string text);
  void drawLabels(const Layout& at) const;
  void drawTools(const Layout& at) const;

  const std::string worldName;
  std::string placing;  // place waiting for a tap, or empty
  world::Map map;
  bool unreadable = false;  // map.txt exists but could not be read: never overwrite it
  world::Terrain before[world::Map::H][world::Map::W] = {};
  bool canUndo = false;
  int tool = TOOL_PIN;
  int cursorX = world::Map::W / 2;
  int cursorY = world::Map::H / 2;
  bool showCursor = false;  // only once keys or buttons are used
  bool stroking = false;
  bool changed = false;
  bool unsaved = false;  // the last save failed; tried again on leaving
  int lastX = 0;
  int lastY = 0;
  int rendersSinceClean = 0;
  std::string status;
  OptionPopup popup;
};
