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
  // Tool numbers: 0 is the pin, 1 to 9 paint with a brush of the open set, then
  // the button that switches the set and two one-shot buttons.
  static constexpr int TOOL_PIN = 0;
  static constexpr int TOOL_SET = world::BRUSH_COUNT + 1;
  static constexpr int TOOL_UNDO = world::BRUSH_COUNT + 2;
  static constexpr int TOOL_NEW = world::BRUSH_COUNT + 3;
  static constexpr int TOOL_COUNT = world::BRUSH_COUNT + 4;

  struct Layout {
    int cell;
    int mapX;
    int mapY;
    int toolX;
    int toolY;
    int toolW;
    int toolH;
    int toolColumns;
    int textX;  // back arrow, title and status
    int textW;
    bool beside;  // tools and text beside the map, not around it (short screens)
  };
  Layout layout() const;
  static int toolAt(const Layout& at, int x, int y);
  bool tileAt(int x, int y, int& col, int& row) const;

  bool handleKeys();
  void pickTool(int tool);
  void switchBrushes();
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
  world::Brushes brushes = world::Brushes::Land;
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
