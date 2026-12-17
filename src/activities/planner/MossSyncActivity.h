#pragma once

#include <string>
#include <vector>

#include "MossGoogle.h"
#include "activities/UiListActivity.h"

// Moss Google backup screen: sign in once with a code typed on a phone, then
// "Back up now" copies /moss to the "Moss sync" folder in Google Drive.
class MossSyncActivity final : public UiListActivity {
 public:
  MossSyncActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&& lock) override;

 private:
  enum class Mode { List, Busy, Code };
  enum class Row { Setup, SignIn, BackUp, SignOut };

  int listCount() const override { return static_cast<int>(rowItems.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override { return "Google backup"; }

  void rebuildRows();
  // Runs `next` once Wi-Fi is up and the clock is set, asking for a network if needed.
  void withNetwork(void (MossSyncActivity::*next)());
  void startSignIn();
  void pollSignIn();
  void runBackup();
  void showBusy(const char* text);
  void showList(std::string message);

  Mode mode = Mode::List;
  std::vector<Row> rows;
  std::vector<freeink::ui::ListItem> rowItems;
  std::string busyText;
  std::string message;  // result of the last action, under the first row
  mossgoogle::DeviceCode code;
  unsigned long nextPollMs = 0;
  bool wifiStarted = false;
};
