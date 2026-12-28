#pragma once

#include <string>
#include <vector>

#include "MossMood.h"
#include "activities/UiListActivity.h"

// Energy and mood check-in: tap one of five battery icons and one of five
// faces, then Save. Recent check-ins list below; a 7-day chart sits on the right.
class MossMoodActivity final : public UiListActivity {
 public:
  MossMoodActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  bool takesBluetoothTyping() const override { return true; }

 private:
  int listCount() const override { return static_cast<int>(rowItems.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int) override {}
  const char* headerTitle() const override { return headerText; }
  void drawFooter() override;
  // Keyboard: arrows or 1 to 5 pick, Enter saves, Esc leaves.
  bool handleCustomInput() override;

  static constexpr freeink::ui::ActionId ACTION_ENERGY = ACTION_USER;
  static constexpr freeink::ui::ActionId ACTION_MOOD = ACTION_USER + 1;
  static constexpr freeink::ui::ActionId ACTION_SAVE = ACTION_USER + 2;
  static void choiceTrampoline(const freeink::ui::ActionEvent& event, void* user);
  static void saveTrampoline(const freeink::ui::ActionEvent& event, void* user);

  void reload();
  void save();

  int energy = 0;  // 0 = not picked
  int mood = 0;
  bool onMood = false;   // the row the keyboard changes
  bool showRow = false;  // only once keys are used
  std::vector<MossMood::Entry> entries;
  std::vector<MossMood::Day> days;
  std::vector<std::string> labels;
  std::vector<std::string> values;
  std::vector<freeink::ui::ListItem> rowItems;
  freeink::ui::Rect energyLabel{};
  freeink::ui::Rect moodLabel{};
  freeink::ui::Rect chart{};
  char headerText[40] = "Energy & mood";
};
