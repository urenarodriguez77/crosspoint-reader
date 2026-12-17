#pragma once

#include <vector>

#include "MossPages.h"
#include "activities/UiListActivity.h"

// Moss writing pages: "+ New page" and the saved pages, newest first.
class MossWriterListActivity final : public UiListActivity {
 public:
  MossWriterListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  bool takesBluetoothTyping() const override { return true; }

 private:
  int listCount() const override { return static_cast<int>(rowItems.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override { return "Moss writing"; }
  // Bluetooth keyboard: arrows move, Enter opens, Esc goes back.
  bool handleCustomInput() override;

  void reload();
  void openPage(const std::string& path);

  std::vector<MossPage> pages;
  std::vector<freeink::ui::ListItem> rowItems;
};
