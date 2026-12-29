#include "MossMoodActivity.h"

#include <BlePageTurner.h>
#include <GfxRenderer.h>

#include <algorithm>
#include <cstdio>

#include "FreeInkUIIcon.h"
#include "MappedInputManager.h"
#include "MossIcons.h"
#include "components/UIScale.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {
constexpr int LEFT_PERCENT = 56;  // selectors and history; the chart gets the rest
constexpr int16_t GAP = 8;
constexpr int16_t CHOICE_H = 52;
constexpr int16_t CHOICE_H_SHORT = 40;  // both rows and Save must fit
constexpr int16_t SAVE_H = 44;
constexpr int RECENT = 12;
const freeink::Icon* const ENERGY_ICONS[MossMood::LEVELS] = {&icon_moss_e1_32, &icon_moss_e2_32, &icon_moss_e3_32,
                                                             &icon_moss_e4_32, &icon_moss_e5_32};
const freeink::Icon* const MOOD_ICONS[MossMood::LEVELS] = {&icon_moss_m1_32, &icon_moss_m2_32, &icon_moss_m3_32,
                                                           &icon_moss_m4_32, &icon_moss_m5_32};
const char* const ENERGY_WORDS[MossMood::LEVELS + 1] = {"pick one", "drained", "low", "okay", "good", "charged"};
const char* const MOOD_WORDS[MossMood::LEVELS + 1] = {"pick one", "awful", "low", "meh", "good", "great"};

// Half the ink whitened in a checker pattern: the "gray" used across Moss.
void fade(const GfxRenderer& r, const int x, const int y, const int w, const int h) {
  for (int py = y; py < y + h; ++py) {
    for (int px = x + ((x + py) & 1); px < x + w; px += 2) r.drawPixel(px, py, false);
  }
}
}  // namespace

MossMoodActivity::MossMoodActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("MossMood", renderer, mappedInput) {}

void MossMoodActivity::onEnter() {
  UiListActivity::onEnter();
  app.on(ACTION_ENERGY, &MossMoodActivity::choiceTrampoline, this);
  app.on(ACTION_MOOD, &MossMoodActivity::choiceTrampoline, this);
  app.on(ACTION_SAVE, &MossMoodActivity::saveTrampoline, this);
  reload();
}

void MossMoodActivity::choiceTrampoline(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<MossMoodActivity*>(user);
  // Tapping the picked level again clears it.
  int& level = event.action == ACTION_ENERGY ? self->energy : self->mood;
  level = level == event.value ? 0 : event.value;
  snprintf(self->headerText, sizeof(self->headerText), "Energy & mood");
  self->requestUpdate();
}

void MossMoodActivity::saveTrampoline(const fui::ActionEvent&, void* user) {
  static_cast<MossMoodActivity*>(user)->save();
}

void MossMoodActivity::save() {
  app.clearTapFlash();
  if (energy == 0 && mood == 0) {
    snprintf(headerText, sizeof(headerText), "Pick energy or mood first");
  } else if (!MossMood::append(energy, mood)) {
    snprintf(headerText, sizeof(headerText), "Could not save");
  } else {
    snprintf(headerText, sizeof(headerText), "Saved. Thanks for checking in");
    energy = 0;
    mood = 0;
    onMood = false;
    reload();
  }
  requestUpdate();
}

void MossMoodActivity::reload() {
  entries = MossMood::recent(RECENT);
  days = MossMood::lastDays();
  labels.clear();
  values.clear();
  rowItems.clear();
  labels.reserve(entries.size() + 1);
  values.reserve(entries.size() + 1);
  for (const auto& e : entries) {
    labels.push_back(e.when);
    char v[40];
    snprintf(v, sizeof(v), "Energy %s  -  Mood %s", e.energy ? std::to_string(e.energy).c_str() : "-",
             e.mood ? std::to_string(e.mood).c_str() : "-");
    values.emplace_back(v);
  }
  if (entries.empty()) {
    labels.emplace_back("No check-ins yet");
    values.emplace_back("");
  }
  for (size_t i = 0; i < labels.size(); ++i) {
    fui::ListItem item;
    item.label = labels[i].c_str();
    item.value = values[i].empty() ? nullptr : values[i].c_str();
    item.actionValue = static_cast<int16_t>(i);
    if (i == 0) item.sectionHeading = "Recent";
    rowItems.push_back(item);
  }
  nav.selected = 0;
  requestUpdate();
}

bool MossMoodActivity::handleCustomInput() {
  bleturner::TypedKey key;
  while (bleturner::popTypedKey(key)) {
    using S = bleturner::TypedSpecial;
    if (key.special == S::Escape) {
      finish();
      return true;
    }
    if (key.special == S::Enter) {
      save();
      return true;
    }
    int& level = onMood ? mood : energy;
    if (key.special == S::Up || key.special == S::Down || key.special == S::Tab) {
      onMood = !onMood;
    } else if (key.special == S::Left || key.special == S::Right) {
      level = std::clamp(level + (key.special == S::Right ? 1 : -1), 0, MossMood::LEVELS);
    } else if (key.ch >= '0' && key.ch < '1' + MossMood::LEVELS) {
      level = key.ch - '0';
      if (key.ch != '0') onMood = true;  // two digits fill in both rows
    } else {
      continue;
    }
    showRow = true;
    requestUpdate();
  }
  return false;
}

void MossMoodActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
                  static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
                  static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height) + metrics.buttonHintsHeight),
                  static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  const fui::Rect body = screen.body();
  const auto leftW = static_cast<int16_t>(body.width * LEFT_PERCENT / 100);
  chart = fui::Rect{static_cast<int16_t>(body.x + leftW + 2 * GAP), body.y,
                    static_cast<int16_t>(body.width - leftW - 3 * GAP), body.height};
  const int bodyFont = uiScaleSpec().bodyFontId;
  const int16_t labelH = static_cast<int16_t>(renderer.getLineHeight(bodyFont) + 4);
  const auto cellW = static_cast<int16_t>((leftW - 2 * GAP - (MossMood::LEVELS - 1) * GAP) / MossMood::LEVELS);
  const auto left = static_cast<int16_t>(body.x + GAP);

  const int16_t choiceH = UITheme::shortScreen() ? CHOICE_H_SHORT : CHOICE_H;

  // Two rows of five icons, each under its label, then Save.
  int16_t y = body.y;
  auto choiceRow = [&](fui::Rect& label, const freeink::Icon* const* icons, const fui::ActionId action,
                       const int picked) {
    label = fui::Rect{left, y, static_cast<int16_t>(leftW - 2 * GAP), labelH};
    y = static_cast<int16_t>(y + labelH);
    for (int i = 0; i < MossMood::LEVELS; ++i) {
      fui::ButtonProps b;
      b.icon = fui::bitmapFromIcon(*icons[i]);
      b.action = action;
      b.value = static_cast<int16_t>(i + 1);
      if (picked == i + 1) b.state = fui::StateSelected;
      screen.button(b, fui::Rect{static_cast<int16_t>(left + i * (cellW + GAP)), y, cellW, choiceH});
    }
    y = static_cast<int16_t>(y + choiceH + GAP);
  };
  choiceRow(energyLabel, ENERGY_ICONS, ACTION_ENERGY, energy);
  choiceRow(moodLabel, MOOD_ICONS, ACTION_MOOD, mood);
  fui::ButtonProps saveButton;
  saveButton.label = "Save check-in";
  saveButton.icon = fui::bitmapFromIcon(icon_moss_mood_20);
  saveButton.action = ACTION_SAVE;
  screen.button(saveButton, fui::Rect{left, y, static_cast<int16_t>(leftW - 2 * GAP), SAVE_H});
  y = static_cast<int16_t>(y + SAVE_H + GAP);

  // History fills the rest of the left column.
  screen.insetContent(fui::Insets{static_cast<int16_t>(y - body.y), static_cast<int16_t>(body.width - leftW), 0, 0});
  fui::ListProps props;
  props.items = rowItems.data();
  props.count = static_cast<uint16_t>(rowItems.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  syncListViewport(screen, props);
  screen.list(props);
}

void MossMoodActivity::drawFooter() {
  UiListActivity::drawFooter();
  if (chart.empty()) return;
  const int bodyFont = uiScaleSpec().bodyFontId;
  char text[48];
  if (showRow) {
    const fui::Rect& row = onMood ? moodLabel : energyLabel;
    renderer.fillRect(row.x, row.y + row.height - 3, row.width, 2);
  }
  snprintf(text, sizeof(text), "Energy: %s", ENERGY_WORDS[energy]);
  renderer.drawText(bodyFont, energyLabel.x, energyLabel.y, text, true, EpdFontFamily::BOLD);
  snprintf(text, sizeof(text), "Mood: %s", MOOD_WORDS[mood]);
  renderer.drawText(bodyFont, moodLabel.x, moodLabel.y, text, true, EpdFontFamily::BOLD);

  // 7-day chart: per day an energy bar (black) and a mood bar (gray), 1 to 5.
  renderer.fillRect(chart.x - GAP, chart.y, 1, chart.height);
  const int lineH = renderer.getLineHeight(bodyFont);
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
  renderer.drawText(bodyFont, chart.x, chart.y, "Last 7 days", true, EpdFontFamily::BOLD);
  const int legendY = chart.y + lineH + 4;
  renderer.fillRect(chart.x, legendY + 3, 10, 10);
  renderer.drawText(SMALL_FONT_ID, chart.x + 14, legendY, "Energy");
  const int moodX = chart.x + 14 + renderer.getTextWidth(SMALL_FONT_ID, "Energy") + 16;
  renderer.fillRect(moodX, legendY + 3, 10, 10);
  fade(renderer, moodX, legendY + 3, 10, 10);
  renderer.drawText(SMALL_FONT_ID, moodX + 14, legendY, "Mood");

  const int top = legendY + smallH + 10;
  const int baseline = chart.y + chart.height - smallH - 6;
  const int plotH = baseline - top;
  if (plotH < 40) return;
  if (days.empty()) {
    renderer.drawText(SMALL_FONT_ID, chart.x, top, "Set the clock (sync once) to see days.");
    return;
  }
  // Faint guide lines at levels 1, 3 and 5.
  for (const int level : {1, 3, 5}) {
    const int gy = baseline - plotH * level / MossMood::LEVELS;
    for (int gx = chart.x; gx < chart.x + chart.width; gx += 4) renderer.drawPixel(gx, gy);
  }
  renderer.fillRect(chart.x, baseline, chart.width, 1);
  const int slot = chart.width / MossMood::CHART_DAYS;
  const int barW = std::max(4, (slot - 6) / 2);
  for (size_t d = 0; d < days.size(); ++d) {
    const int x = chart.x + static_cast<int>(d) * slot + (slot - 2 * barW - 2) / 2;
    const int eh = static_cast<int>(plotH * days[d].energy / MossMood::LEVELS);
    const int mh = static_cast<int>(plotH * days[d].mood / MossMood::LEVELS);
    if (eh > 0) renderer.fillRect(x, baseline - eh, barW, eh);
    if (mh > 0) {
      renderer.fillRect(x + barW + 2, baseline - mh, barW, mh);
      fade(renderer, x + barW + 2, baseline - mh, barW, mh);
    }
    const char letter[2] = {days[d].letter, 0};
    const bool today = d + 1 == days.size();
    renderer.drawText(SMALL_FONT_ID, x + barW - renderer.getTextWidth(SMALL_FONT_ID, letter) / 2, baseline + 4, letter,
                      true, today ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
  }
}
