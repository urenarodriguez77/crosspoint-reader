#include "MossWorldMapActivity.h"

#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "MappedInputManager.h"
#include "MossPopup.h"
#include "MossWorldKit.h"
#include "MossWriterActivity.h"
#include "activities/RenderLock.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {
constexpr int TITLE_H = 34;
constexpr int TOOL_H = 50;
constexpr int TOOL_COLUMNS_BESIDE = 4;
constexpr int GAP = 6;
constexpr int SAMPLE_CELL = 24;
constexpr int BACK_W = 34;  // back arrow before the title
// Fast refreshes leave ghosting on e-ink; a half refresh every so often cleans it.
constexpr int CLEAN_EVERY = 30;
constexpr const char* READY = "Pick a pin, or a spot for a new place";
}  // namespace

MossWorldMapActivity::MossWorldMapActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                           std::string worldName, std::string place)
    : Activity("MossWorldMap", renderer, mappedInput), worldName(std::move(worldName)), placing(std::move(place)) {}

void MossWorldMapActivity::onEnter() {
  Activity::onEnter();
  auto& store = MossWorldKit::store();
  bool saved = true;
  brushes = world::brushesFor(store.genre(worldName));
  const auto state = store.loadMap(worldName, map);
  unreadable = state == world::MapState::Unreadable;
  if (state == world::MapState::Missing) {
    map.generate(MossWorldKit::random().next(), brushes);
    saved = save();
  }
  if (const world::Pin* pin = map.pinOf(placing)) {
    cursorX = pin->x;
    cursorY = pin->y;
    showCursor = true;
    status = placing;
    placing.clear();
  } else if (!placing.empty()) {
    status = "Choose where " + placing + " goes";
  } else {
    status = READY;
  }
  if (!saved) status = world::messageFor(world::Result::IoError);
  if (unreadable) status = "Could not read map.txt. Check the SD card.";
  rendersSinceClean = CLEAN_EVERY;  // first paint is a clean one
  requestUpdate();
}

void MossWorldMapActivity::onExit() {
  // The render lock is held here, so nothing on this path may set the status.
  endStroke();
  if (unsaved && !save()) LOG_ERR("WORLD", "Map changes were not saved");
  popup.dismiss();
  Activity::onExit();
}

MossWorldMapActivity::Layout MossWorldMapActivity::layout() const {
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  Layout at;
  at.beside = UITheme::shortScreen();
  if (at.beside) {
    at.cell = std::max(1, (safe.height - 4) / world::Map::H);
    at.mapX = safe.x + 2;
    at.mapY = safe.y + (safe.height - at.cell * world::Map::H) / 2;
    at.textX = at.mapX + at.cell * world::Map::W + 2 * GAP;
    at.textW = safe.x + safe.width - at.textX - GAP;
    at.toolColumns = TOOL_COLUMNS_BESIDE;
    at.toolW = at.textW / at.toolColumns;
    at.toolX = at.textX;
    at.toolY = at.mapY + 2 * TITLE_H - GAP;
    const int rows = (TOOL_COUNT + at.toolColumns - 1) / at.toolColumns;
    at.toolH = (safe.y + safe.height - at.toolY - 2) / rows;
    return at;
  }
  at.toolColumns = TOOL_COUNT;
  at.cell = std::max(
      1, std::min((safe.width - 4) / world::Map::W, (safe.height - TITLE_H - TOOL_H - 2 * GAP) / world::Map::H));
  at.mapX = safe.x + (safe.width - at.cell * world::Map::W) / 2;
  at.mapY = safe.y + TITLE_H;
  at.textX = at.mapX;
  at.textW = at.cell * world::Map::W;
  at.toolW = safe.width / TOOL_COUNT;
  at.toolH = TOOL_H;
  at.toolX = safe.x + (safe.width - at.toolW * TOOL_COUNT) / 2;
  at.toolY = safe.y + safe.height - TOOL_H - 2;
  return at;
}

int MossWorldMapActivity::toolAt(const Layout& at, const int x, const int y) {
  if (x < at.toolX || y < at.toolY || x >= at.toolX + at.toolW * at.toolColumns) return -1;
  const int index = (y - at.toolY) / at.toolH * at.toolColumns + (x - at.toolX) / at.toolW;
  return index < TOOL_COUNT ? index : -1;
}

bool MossWorldMapActivity::tileAt(const int x, const int y, int& col, int& row) const {
  const Layout at = layout();
  if (x < at.mapX || y < at.mapY) return false;
  col = (x - at.mapX) / at.cell;
  row = (y - at.mapY) / at.cell;
  return world::Map::inside(col, row);
}

void MossWorldMapActivity::setStatus(std::string text) {
  RenderLock lock(*this);
  status = std::move(text);
  lock.unlock();
  requestUpdate();
}

bool MossWorldMapActivity::save() {
  if (unreadable) return true;
  unsaved = !MossWorldKit::store().saveMap(worldName, map);
  return !unsaved;
}

void MossWorldMapActivity::saveAndSay(std::string done) {
  setStatus(save() ? std::move(done) : std::string(world::messageFor(world::Result::IoError)));
}

// --- Painting ------------------------------------------------------------------

void MossWorldMapActivity::beginStroke() {
  if (stroking) return;
  stroking = true;
  changed = false;
}

// Paints a straight line from the last tile, so a fast finger leaves no gaps.
// Tiles are single bytes, so this does not wait for a refresh in progress.
void MossWorldMapActivity::paintTo(const int col, const int row) {
  const auto terrain = world::brush(brushes, tool - 1);
  const int steps = std::max(std::abs(col - lastX), std::abs(row - lastY));
  bool painted = false;
  for (int i = 0; i <= steps; ++i) {
    const int x = steps == 0 ? col : lastX + (col - lastX) * i / steps;
    const int y = steps == 0 ? row : lastY + (row - lastY) * i / steps;
    if (map.tiles[y][x] == terrain) continue;
    // Kept only once something changes, so an empty stroke does not use up the undo.
    if (!changed) memcpy(before, map.tiles, sizeof(before));
    changed = true;
    map.tiles[y][x] = terrain;
    painted = true;
  }
  lastX = col;
  lastY = row;
  if (painted) requestUpdate();
}

bool MossWorldMapActivity::endStroke() {
  if (!stroking) return true;
  stroking = false;
  if (!changed) return true;
  canUndo = true;
  return save();
}

void MossWorldMapActivity::undo() {
  if (!canUndo) {
    setStatus("Nothing to undo");
    return;
  }
  // Undo again to redo.
  for (int y = 0; y < world::Map::H; ++y) {
    for (int x = 0; x < world::Map::W; ++x) std::swap(before[y][x], map.tiles[y][x]);
  }
  saveAndSay("Undone. Undo again to redo.");
}

void MossWorldMapActivity::newLand() {
  memcpy(before, map.tiles, sizeof(before));
  canUndo = true;
  map.generate(MossWorldKit::random().next(), brushes);
  saveAndSay(brushes == world::Brushes::City ? "New city. Undo brings the old map back."
                                             : "New land. Undo brings the old map back.");
}

void MossWorldMapActivity::askNewLand() {
  const bool city = brushes == world::Brushes::City;
  const char* options[] = {"Keep this map", city ? "Make a new city" : "Make new land"};
  popup.show(city ? "New city?" : "New land?", "The whole map changes. Your pins stay where they are.", options, 2, 0,
             [this](const int choice) {
               if (choice == 1) newLand();
             });
  requestUpdate();
}

// --- Pins ----------------------------------------------------------------------

void MossWorldMapActivity::putPin(const std::string& place, const int col, const int row) {
  RenderLock lock(*this);
  const bool put = map.setPin(place, col, row);
  if (put) placing.clear();
  lock.unlock();
  if (put) {
    saveAndSay(place);
  } else {
    setStatus("That spot is taken. Choose another one.");
  }
}

void MossWorldMapActivity::newPlace(const int col, const int row) {
  auto editor = makeUniqueNoThrow<KeyboardEntryActivity>(
      renderer, mappedInput, "Name (or keep this one)",
      world::makeName(world::Kind::Place, MossWorldKit::store().genre(worldName), MossWorldKit::random()),
      world::MAX_NAME, InputType::Text);
  if (!editor) return;
  startActivityForResult(std::move(editor), [this, col, row](const ActivityResult& result) {
    if (result.isCancelled) return;
    world::Entry entry;
    const auto made = MossWorldKit::store().create(worldName, world::Kind::Place,
                                                   std::get<KeyboardResult>(result.data).text, nullptr, entry);
    if (made == world::Result::Ok) {
      putPin(entry.name, col, row);
    } else {
      setStatus(world::messageFor(made));
    }
  });
}

void MossWorldMapActivity::choosePlace(const int col, const int row) {
  std::vector<std::string> names;
  for (auto& e : MossWorldKit::store().entries(worldName, world::Kind::Place)) {
    if (!map.pinOf(e.name)) names.push_back(std::move(e.name));
  }
  if (names.empty()) {
    newPlace(col, row);
    return;
  }
  std::vector<const char*> labels = {"+ New place"};
  labels.reserve(names.size() + 1);
  for (const auto& name : names) labels.push_back(name.c_str());
  popup.show("Which place is here?", labels.data(), static_cast<int>(labels.size()), 0,
             [this, col, row, names](const int choice) {
               if (choice == 0) {
                 newPlace(col, row);
               } else {
                 putPin(names[choice - 1], col, row);
               }
             });
  requestUpdate();
}

void MossWorldMapActivity::openPage(const std::string& place) {
  world::Entry entry;
  if (!MossWorldKit::store().find(worldName, place, entry)) {
    setStatus("This place has no page any more");
    return;
  }
  auto writer = makeUniqueNoThrow<MossWriterActivity>(renderer, mappedInput,
                                                      MossWorldKit::store().pathOf(worldName, entry.kind, entry.name));
  if (!writer) {
    LOG_ERR("WORLD", "OOM: writer");
    return;
  }
  startActivityForResult(std::move(writer), [this](const ActivityResult&) { rendersSinceClean = CLEAN_EVERY; });
}

void MossWorldMapActivity::openPinMenu(const std::string& place) {
  const char* options[] = {"Open page", "Move", "Take off the map"};
  popup.show(place.c_str(), options, 3, 0, [this, place](const int choice) {
    if (choice == 0) openPage(place);
    if (choice == 1) {
      placing = place;
      setStatus("Choose where " + place + " goes");
    }
    if (choice == 2) {
      RenderLock lock(*this);
      map.removePin(place);
      lock.unlock();
      saveAndSay(place + " is off the map. Its page is still there.");
    }
  });
  requestUpdate();
}

// --- Input ---------------------------------------------------------------------

void MossWorldMapActivity::switchBrushes() {
  RenderLock lock(*this);
  const bool city = brushes == world::Brushes::Land;
  brushes = city ? world::Brushes::City : world::Brushes::Land;
  tool = TOOL_PIN;
  lock.unlock();
  setStatus(city ? "City brushes" : "Land brushes");
}

void MossWorldMapActivity::pickTool(const int next) {
  if (unreadable) return;
  if (next == TOOL_SET) {
    switchBrushes();
    return;
  }
  if (next == TOOL_UNDO) {
    undo();
    return;
  }
  if (next == TOOL_NEW) {
    askNewLand();
    return;
  }
  tool = next;
  placing.clear();
  setStatus(tool == TOOL_PIN ? READY : std::string("Painting: ") + world::brushName(brushes, tool - 1));
}

void MossWorldMapActivity::useTool(const int col, const int row) {
  if (unreadable) return;
  if (!placing.empty()) {
    putPin(std::string(placing), col, row);
    return;
  }
  if (tool != TOOL_PIN) {
    beginStroke();
    lastX = col;
    lastY = row;
    paintTo(col, row);
    if (!endStroke()) setStatus(world::messageFor(world::Result::IoError));
    return;
  }
  // A fingertip covers about one tile on each side, so take the nearest pin.
  const world::Pin* pin = map.pinAt(col, row);
  for (int dy = -1; dy <= 1 && !pin; ++dy) {
    for (int dx = -1; dx <= 1 && !pin; ++dx) pin = map.pinAt(col + dx, row + dy);
  }
  if (pin) {
    openPinMenu(std::string(pin->place));
  } else {
    choosePlace(col, row);
  }
}

bool MossWorldMapActivity::handleKeys() {
  bleturner::TypedKey key;
  while (bleturner::popTypedKey(key)) {
    using S = bleturner::TypedSpecial;
    int dx = 0;
    int dy = 0;
    if (key.special == S::Escape) {
      if (placing.empty()) {
        finish();
      } else {
        placing.clear();
        setStatus(READY);
      }
      return true;
    }
    if (key.special == S::Left) dx = -1;
    if (key.special == S::Right) dx = 1;
    if (key.special == S::Up) dy = -1;
    if (key.special == S::Down) dy = 1;
    if (dx != 0 || dy != 0) {
      cursorX = std::clamp(cursorX + dx, 0, world::Map::W - 1);
      cursorY = std::clamp(cursorY + dy, 0, world::Map::H - 1);
      showCursor = true;
      requestUpdate();
    } else if (key.special == S::Enter || key.ch == ' ') {
      showCursor = true;
      useTool(cursorX, cursorY);
      return true;
    } else if (key.ch >= '0' && key.ch <= '9') {
      pickTool(key.ch - '0');
    } else if (key.special == S::Tab) {
      pickTool(TOOL_SET);
    } else if (key.ch == 'u' || key.ch == 'U') {
      pickTool(TOOL_UNDO);
    } else if (key.ch == 'g' || key.ch == 'G') {
      pickTool(TOOL_NEW);
      return true;
    }
  }
  return false;
}

void MossWorldMapActivity::loop() {
  using B = MappedInputManager::Button;
  if (MossPopup::input(popup, mappedInput, [this] { requestUpdate(); })) return;
  if (handleKeys()) return;

  int x = 0;
  int y = 0;
  int col = 0;
  int row = 0;
  // Painting follows the finger; everything else acts when it lifts.
  if (tool != TOOL_PIN && placing.empty() && !unreadable) {
    const bool pressed = mappedInput.wasScreenTouchPressed(x, y);
    if (pressed || (stroking && mappedInput.isScreenTouchHeld(x, y))) {
      if (tileAt(x, y, col, row)) {
        if (!stroking) {
          beginStroke();
          lastX = col;
          lastY = row;
        }
        paintTo(col, row);
      }
      if (stroking) return;
    }
    if (stroking && (mappedInput.wasScreenTouchReleased() || !mappedInput.isScreenTouchHeld(x, y))) {
      if (!endStroke()) setStatus(world::messageFor(world::Result::IoError));
      return;
    }
  }
  // After the strokes: a quick one to the right is also the Back swipe.
  if (mappedInput.wasReleased(B::Back)) {
    finish();
    return;
  }
  if (mappedInput.wasScreenTapped(x, y)) {
    const Layout at = layout();
    const int picked = toolAt(at, x, y);
    if (picked >= 0) {
      pickTool(picked);
    } else if (tileAt(x, y, col, row)) {
      showCursor = false;
      useTool(col, row);
    } else if (y < at.mapY + (at.beside ? TITLE_H : 0) && x >= at.textX && x < at.textX + at.textW / 3) {
      finish();  // the arrow and the title
    }
    return;
  }

  const int step = mappedInput.wasPressed(B::NavNext) ? 1 : mappedInput.wasPressed(B::NavPrevious) ? -1 : 0;
  if (step != 0) {
    constexpr int TILES = world::Map::W * world::Map::H;
    const int next = (cursorY * world::Map::W + cursorX + step + TILES) % TILES;
    cursorX = next % world::Map::W;
    cursorY = next / world::Map::W;
    showCursor = true;
    requestUpdate();
  } else if (mappedInput.wasReleased(B::Confirm)) {
    showCursor = true;
    useTool(cursorX, cursorY);
  }
}

// --- Drawing -------------------------------------------------------------------

void MossWorldMapActivity::drawLabels(const Layout& at) const {
  const int lineH = renderer.getLineHeight(SMALL_FONT_ID);
  const int right = at.mapX + at.cell * world::Map::W;
  for (const auto& pin : map.pins) {
    const int width = renderer.getTextWidth(SMALL_FONT_ID, pin.place.c_str());
    int x = at.mapX + (pin.x + 1) * at.cell + 2;
    if (x + width + 2 > right) x = at.mapX + pin.x * at.cell - width - 4;
    if (x < at.mapX) continue;
    const int y = at.mapY + pin.y * at.cell + (at.cell - lineH) / 2;
    renderer.fillRect(x - 1, y, width + 3, lineH, false);
    renderer.drawText(SMALL_FONT_ID, x, y, pin.place.c_str());
  }
}

void MossWorldMapActivity::drawTools(const Layout& at) const {
  MossWorldInk ink(renderer);
  // A one-terrain map to draw each brush's sample tile from.
  static world::Map sample;
  const int lineH = renderer.getLineHeight(SMALL_FONT_ID);
  for (int i = 0; i < TOOL_COUNT; ++i) {
    const int x = at.toolX + i % at.toolColumns * at.toolW;
    const int y = at.toolY + i / at.toolColumns * at.toolH;
    const bool terrain = i > TOOL_PIN && i <= world::BRUSH_COUNT;
    const char* label = i == TOOL_PIN    ? "Places"
                        : i == TOOL_SET  ? brushes == world::Brushes::City ? "Land" : "City"
                        : i == TOOL_UNDO ? "Undo"
                        : i == TOOL_NEW  ? "New"
                                         : world::brushName(brushes, i - 1);
    const int centerX = x + at.toolW / 2;
    if (terrain) {
      std::fill(&sample.tiles[0][0], &sample.tiles[0][0] + world::Map::W * world::Map::H, world::brush(brushes, i - 1));
      world::drawTile(ink, sample, 5, 5, centerX - SAMPLE_CELL / 2, y + 4, SAMPLE_CELL);
    } else if (i == TOOL_SET) {
      // Two arrows past each other: swaps the brushes.
      const int cy = y + 4 + SAMPLE_CELL / 2;
      renderer.fillRect(centerX - 9, cy - 5, 18, 2);
      renderer.fillRect(centerX - 9, cy + 3, 18, 2);
      for (int d = 0; d < 5; ++d) {
        renderer.fillRect(centerX + 8 - d, cy - 4 - d, 2, 2 * d + 1);
        renderer.fillRect(centerX - 9 + d, cy + 4 - d, 2, 2 * d + 1);
      }
    } else if (i == TOOL_PIN) {
      world::drawPin(ink, centerX, y + 4 + SAMPLE_CELL / 2, 9);
    } else {
      // Undo: a left arrow. New: a plus.
      const int cy = y + 4 + SAMPLE_CELL / 2;
      renderer.fillRect(centerX - 9, cy - 1, 18, 3);
      if (i == TOOL_NEW) {
        renderer.fillRect(centerX - 1, cy - 9, 3, 18);
      } else {
        for (int d = 0; d < 7; ++d) {
          renderer.fillRect(centerX - 9 + d, cy - d, 2, 2 * d + 1);
        }
      }
    }
    const std::string shown = renderer.truncatedText(SMALL_FONT_ID, label, at.toolW - 4);
    renderer.drawText(SMALL_FONT_ID, centerX - renderer.getTextWidth(SMALL_FONT_ID, shown.c_str()) / 2,
                      y + at.toolH - lineH - (at.beside ? 3 : 2), shown.c_str());
    renderer.drawRect(x + 1, y, at.toolW - 2, at.toolH - (at.beside ? 2 : 0), i == tool ? 3 : 1, true);
  }
}

void MossWorldMapActivity::render(RenderLock&&) {
  if (popup.processRender(renderer, mappedInput)) return;
  const Layout at = layout();
  renderer.clearScreen();

  const int lineH = renderer.getLineHeight(SMALL_FONT_ID);
  const int textTop = at.beside ? at.mapY : at.mapY - TITLE_H;
  const int right = at.textX + at.textW;
  const std::string title = renderer.truncatedText(UI_12_FONT_ID, worldName.c_str(),
                                                   (at.beside ? at.textW : at.textW / 3) - BACK_W, EpdFontFamily::BOLD);
  const int arrowY = textTop + TITLE_H / 2;
  renderer.fillRect(at.textX, arrowY - 1, 20, 2);
  for (int d = 0; d < 8; ++d) {
    renderer.fillRect(at.textX + d, arrowY - 1 - d, 2, 2);
    renderer.fillRect(at.textX + d, arrowY - 1 + d, 2, 2);
  }
  renderer.drawText(UI_12_FONT_ID, at.textX + BACK_W, textTop + (TITLE_H - renderer.getLineHeight(UI_12_FONT_ID)) / 2,
                    title.c_str(), true, EpdFontFamily::BOLD);
  if (at.beside) {
    const std::string note = renderer.truncatedText(SMALL_FONT_ID, status.c_str(), at.textW);
    renderer.drawText(SMALL_FONT_ID, at.textX, textTop + TITLE_H, note.c_str());
  } else {
    const std::string note = renderer.truncatedText(SMALL_FONT_ID, status.c_str(), at.textW * 3 / 5);
    renderer.drawText(SMALL_FONT_ID, right - renderer.getTextWidth(SMALL_FONT_ID, note.c_str()),
                      textTop + (TITLE_H - lineH) / 2, note.c_str());
  }

  if (!unreadable) {
    MossWorldInk ink(renderer);
    world::drawMap(ink, map, at.mapX, at.mapY, at.cell);
    drawLabels(at);
    if (showCursor) {
      const int cx = at.mapX + cursorX * at.cell;
      const int cy = at.mapY + cursorY * at.cell;
      renderer.drawRect(cx - 3, cy - 3, at.cell + 6, at.cell + 6, 1, false);
      renderer.drawRect(cx - 2, cy - 2, at.cell + 4, at.cell + 4, 2, true);
    }
    drawTools(at);
  }
  renderer.drawRect(at.mapX - 1, at.mapY - 1, at.cell * world::Map::W + 2, at.cell * world::Map::H + 2);

  const bool clean = ++rendersSinceClean >= CLEAN_EVERY;
  if (clean) rendersSinceClean = 0;
  renderer.displayBuffer(clean ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
}
