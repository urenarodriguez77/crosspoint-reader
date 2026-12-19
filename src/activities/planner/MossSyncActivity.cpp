#include "MossSyncActivity.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>
#include <TrustedTime.h>
#include <WiFi.h>

#include "MappedInputManager.h"
#include "activities/RenderLock.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "network/HttpDownloader.h"

namespace fui = freeink::ui;

namespace {
constexpr uint32_t CLOCK_WAIT_MS = 8000;
}  // namespace

MossSyncActivity::MossSyncActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("MossSync", renderer, mappedInput) {}

void MossSyncActivity::onEnter() {
  UiListActivity::onEnter();
  rebuildRows();
}

void MossSyncActivity::onExit() {
  UiListActivity::onExit();
  if (wifiStarted) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }
}

void MossSyncActivity::rebuildRows() {
  rows.clear();
  if (!mossgoogle::hasConfig()) {
    rows.push_back(Row::Setup);
  } else if (!mossgoogle::signedIn()) {
    rows.push_back(Row::SignIn);
  } else {
    rows.push_back(Row::BackUp);
    rows.push_back(Row::SignOut);
  }
  rowItems.clear();
  for (size_t i = 0; i < rows.size(); ++i) {
    fui::ListItem item;
    item.actionValue = static_cast<int16_t>(i);
    switch (rows[i]) {
      case Row::Setup:
        item.label = "Set up Google sync";
        item.subtitle = "Put google.json in the moss folder on the SD card. See the setup guide.";
        break;
      case Row::SignIn:
        item.label = "Sign in to Google";
        item.subtitle = "You type a short code on your phone. Moss only sees its own folder.";
        item.bold = true;
        break;
      case Row::BackUp:
        item.label = "Sync now";
        item.subtitle = "Sends and gets changes to tasks, inbox and pages in \"Moss sync\" in your Drive";
        item.bold = true;
        break;
      case Row::SignOut:
        item.label = "Sign out";
        item.subtitle = "Moss forgets the sign-in. Your Drive files stay.";
        break;
    }
    if (i == 0 && !message.empty()) item.subtitle = message.c_str();
    rowItems.push_back(item);
  }
  if (nav.selected >= listCount()) nav.selected = 0;
}

void MossSyncActivity::showBusy(const char* text) {
  {
    RenderLock lock(*this);
    mode = Mode::Busy;
    busyText = text;
  }
  requestUpdate();
}

void MossSyncActivity::showList(std::string text) {
  {
    RenderLock lock(*this);
    mode = Mode::List;
    message = std::move(text);
    rebuildRows();
  }
  requestUpdate();
}

void MossSyncActivity::withNetwork(void (MossSyncActivity::*next)()) {
  auto proceed = [this, next] {
    WiFi.setSleep(false);  // modem sleep stalls TLS transfers
    showBusy("Setting the clock...");
    // Certificates are checked against the date, so the clock must be right.
    trustedtime::syncNow(CLOCK_WAIT_MS);
    if (trustedtime::trustedNow() == 0) {
      showList("Could not get the time from the internet. Try again.");
      return;
    }
    if (ESP.getFreeHeap() < HttpDownloader::MIN_TLS_FREE_HEAP) {
      showList("Not enough memory for a secure connection. Restart and try again.");
      return;
    }
    (this->*next)();
  };
  if (WiFi.status() == WL_CONNECTED) {
    proceed();
    return;
  }
  auto wifi = makeUniqueNoThrow<WifiSelectionActivity>(renderer, mappedInput);
  if (!wifi) {
    LOG_ERR("MOSS", "OOM: wifi");
    return;
  }
  wifiStarted = true;
  app.clearTapFlash();
  startActivityForResult(std::move(wifi), [this, proceed](const ActivityResult& result) {
    if (result.isCancelled) {
      showList("No Wi-Fi, so nothing was sent.");
      return;
    }
    proceed();
  });
}

void MossSyncActivity::startSignIn() {
  showBusy("Asking Google for a code...");
  std::string error;
  mossgoogle::DeviceCode fresh;
  if (!mossgoogle::startSignIn(fresh, error)) {
    showList(error);
    return;
  }
  {
    RenderLock lock(*this);
    code = std::move(fresh);
    mode = Mode::Code;
  }
  nextPollMs = millis() + static_cast<unsigned long>(code.intervalSec) * 1000UL;
  requestUpdate();
}

void MossSyncActivity::pollSignIn() {
  std::string error;
  switch (mossgoogle::pollSignIn(code, error)) {
    case mossgoogle::Poll::Waiting:
      break;
    case mossgoogle::Poll::SlowDown:
      code.intervalSec += 5;
      break;
    case mossgoogle::Poll::Done:
      showList("Signed in. Choose Sync now.");
      return;
    case mossgoogle::Poll::Denied:
      showList("Sign-in was declined on the phone.");
      return;
    case mossgoogle::Poll::Expired:
      showList("The code ran out. Sign in again for a new one.");
      return;
    case mossgoogle::Poll::Failed:
      showList(error.empty() ? "Sign-in failed." : error);
      return;
  }
  nextPollMs = millis() + static_cast<unsigned long>(code.intervalSec) * 1000UL;
}

void MossSyncActivity::runSync() {
  showBusy("Syncing with Google Drive...");
  mossgoogle::SyncResult result;
  if (!mossgoogle::sync(result)) {
    showList(result.error);
    return;
  }
  // One short line for the screen, e.g. "Sent 2, got 1, merged 1. 14 up to date."
  std::string text;
  auto add = [&text](const int n, const char* what) {
    if (n == 0) return;
    text += text.empty() ? "" : ", ";
    text += what;
    text += ' ';
    text += std::to_string(n);
  };
  add(result.sent, "Sent");
  add(result.received, "got");
  add(result.merged, "merged");
  add(result.conflicts, "kept both of");
  add(result.removed, "deleted");
  if (text.empty()) {
    text = "Everything was already in sync (" + std::to_string(result.unchanged) + " files).";
  } else {
    text += ". " + std::to_string(result.unchanged) + " already in sync.";
  }
  if (result.conflicts > 0) text += " Changed on both sides: Drive's copy is saved as a new file.";
  if (result.failed > 0) text = std::to_string(result.failed) + " failed: " + result.error + " " + text;
  showList(text);
}

void MossSyncActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(rows.size())) return;
  nav.selected = index;
  switch (rows[index]) {
    case Row::Setup:
      showList(mossgoogle::hasConfig() ? "" : "google.json is still missing or incomplete.");
      break;
    case Row::SignIn:
      withNetwork(&MossSyncActivity::startSignIn);
      break;
    case Row::BackUp:
      withNetwork(&MossSyncActivity::runSync);
      break;
    case Row::SignOut:
      mossgoogle::signOut();
      showList("Signed out.");
      break;
  }
}

void MossSyncActivity::loop() {
  if (mode == Mode::Code) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      showList("Sign-in cancelled.");
      return;
    }
    if (static_cast<long>(millis() - nextPollMs) >= 0) pollSignIn();
    return;
  }
  if (mode == Mode::Busy) return;
  UiListActivity::loop();
}

void MossSyncActivity::render(RenderLock&& lock) {
  if (mode == Mode::List) {
    UiListActivity::render(std::move(lock));
    return;
  }
  renderer.clearScreen();
  drawChrome();
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  if (mode == Mode::Busy) {
    renderer.drawCenteredText(NOTOSANS_16_FONT_ID, height / 2 - 12, busyText.c_str());
  } else {
    const int lineH = renderer.getLineHeight(NOTOSANS_16_FONT_ID);
    int y = height / 2 - 3 * lineH;
    renderer.drawCenteredText(NOTOSANS_16_FONT_ID, y, "On your phone, open");
    y += lineH;
    renderer.drawCenteredText(NOTOSANS_16_FONT_ID, y, code.verifyUrl.c_str(), true, EpdFontFamily::BOLD);
    y += lineH + 8;
    renderer.drawCenteredText(NOTOSANS_16_FONT_ID, y, "and type this code:");
    y += lineH + 12;
    const int codeH = renderer.getLineHeight(NOTOSANS_18_FONT_ID);
    const int codeW = renderer.getTextWidth(NOTOSANS_18_FONT_ID, code.userCode.c_str(), EpdFontFamily::BOLD);
    const int boxW = codeW + 48;
    renderer.drawRect((width - boxW) / 2, y - 10, boxW, codeH + 20);
    renderer.drawRect((width - boxW) / 2 + 1, y - 9, boxW - 2, codeH + 18);
    renderer.drawCenteredText(NOTOSANS_18_FONT_ID, y, code.userCode.c_str(), true, EpdFontFamily::BOLD);
    y += codeH + 30;
    renderer.drawCenteredText(SMALL_FONT_ID, y, "Waiting for you... Back cancels.");
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void MossSyncActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
                  static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
                  static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height) + metrics.buttonHintsHeight),
                  static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  fui::ListProps props;
  props.items = rowItems.data();
  props.count = static_cast<uint16_t>(rowItems.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  syncListViewport(screen, props);
  screen.list(props);
}
