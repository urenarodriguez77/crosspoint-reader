#pragma once

#include <WorldStore.h>

#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"

// A list of world pages: every page of one kind, or the pages tied to one page
// by [[links]]. Tap a page for its menu.
class MossWorldEntriesActivity final : public UiListActivity {
 public:
  MossWorldEntriesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string worldName,
                           world::Kind kind);
  // The pages `center` links to, then the pages that link to it.
  MossWorldEntriesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string worldName,
                           world::Entry center);

  void onEnter() override;
  void onExit() override;
  void render(RenderLock&& lock) override;
  bool takesBluetoothTyping() const override { return true; }

 private:
  int listCount() const override { return static_cast<int>(rowItems.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override { return header.c_str(); }
  // Keyboard: arrows move, Enter shows the menu, Tab opens the page, typing names a new page.
  bool handleCustomInput() override;

  // Entry shown in a row, or -1 for "+ New ...".
  int entryAt(int row) const;
  void reload(const std::string& select = {});
  void openMenu(const world::Entry& entry);
  void openPage(const world::Entry& entry);
  void openLinks(const world::Entry& entry);
  void openOnMap(const world::Entry& entry);
  void askNewName(std::string initial);
  void askRename(const world::Entry& entry);
  void askLine(const world::Entry& entry);
  void askQuestion(const world::Entry& entry);
  void report(world::Result result, const char* done);

  const std::string worldName;
  const bool showsLinks;
  world::Entry center;  // the page whose links are shown; only its kind is used otherwise
  std::vector<world::Entry> entries;
  size_t outgoing = 0;  // links view: entries before this are linked from the page
  std::vector<std::string> values;
  std::vector<freeink::ui::ListItem> rowItems;
  std::string header;
  std::string addLabel;
  std::string message;
  std::string nextMessage;  // shown by the next reload(), which holds the render lock
  OptionPopup menu;
};
