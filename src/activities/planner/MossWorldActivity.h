#pragma once

#include <WorldStore.h>

#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"

// One world: a row for each kind of page, then the map and a question to answer.
// The right side has the map, small, and the question button for touch.
class MossWorldActivity final : public UiListActivity {
 public:
  MossWorldActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string worldName);

  void onEnter() override;
  void onExit() override;
  void render(RenderLock&& lock) override;
  bool takesBluetoothTyping() const override { return true; }

 private:
  static constexpr int ROW_MAP = world::KIND_COUNT;
  static constexpr int ROW_QUESTION = ROW_MAP + 1;
  static constexpr int ROWS = ROW_QUESTION + 1;
  static constexpr freeink::ui::ActionId ACTION_PANEL = ACTION_USER;  // value: the row it stands for

  int listCount() const override { return static_cast<int>(rowItems.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override { return worldName.c_str(); }
  void drawFooter() override;
  // Keyboard: arrows move, Enter opens, M map, Q question.
  bool handleCustomInput() override;
  static void panelTrampoline(const freeink::ui::ActionEvent& event, void* user);

  void reload();
  void openMap();
  void openKind(world::Kind kind);
  void askQuestion();
  // Names a new page that starts with the question, then opens it.
  void answer(world::Kind kind, std::string question);
  void openPage(const world::Entry& entry);

  const std::string worldName;
  world::Map map;
  world::MapState mapState = world::MapState::Missing;
  int total = 0;
  char countText[world::KIND_COUNT][8] = {};
  std::vector<freeink::ui::ListItem> rowItems;
  freeink::ui::Rect panel{};
  std::string message;
  std::string nextMessage;  // shown by the next reload(), which holds the render lock
  OptionPopup popup;
};
