#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "World.h"

namespace world {

namespace {
struct TerrainInfo {
  char code;
  const char* name;
};
constexpr TerrainInfo TERRAINS[TERRAIN_COUNT] = {
    {'~', "Sea"},   {'.', "Plains"}, {'T', "Forest"}, {'n', "Hills"},  {'^', "Peaks"}, {':', "Desert"},
    {'%', "Swamp"}, {'=', "River"},  {'+', "Road"},   {'h', "Homes"},  {'I', "Tower"}, {'o', "Domes"},
    {'w', "Works"}, {'p', "Park"},   {'P', "Port"},   {'#', "Street"}, {'H', "Rail"}};
constexpr Terrain CITY[BRUSH_COUNT] = {Terrain::Sea,  Terrain::Homes, Terrain::Towers, Terrain::Domes, Terrain::Works,
                                       Terrain::Park, Terrain::Port,  Terrain::Street, Terrain::Rail};

bool terrainFrom(const char code, Terrain& out) {
  for (int i = 0; i < TERRAIN_COUNT; ++i) {
    if (TERRAINS[i].code == code) {
      out = static_cast<Terrain>(i);
      return true;
    }
  }
  return false;
}

// Smooth noise 0..255: random values on a coarse grid, blended between.
int noiseAt(const uint32_t seed, const int x, const int y, const int step) {
  auto corner = [seed](const int cx, const int cy) {
    uint32_t h = seed ^ (static_cast<uint32_t>(cx) * 374761393u) ^ (static_cast<uint32_t>(cy) * 668265263u);
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<int>((h ^ (h >> 16)) & 0xFF);
  };
  const int cx = x / step;
  const int cy = y / step;
  const int fx = x % step;
  const int fy = y % step;
  const int top = corner(cx, cy) * (step - fx) + corner(cx + 1, cy) * fx;
  const int bottom = corner(cx, cy + 1) * (step - fx) + corner(cx + 1, cy + 1) * fx;
  return (top * (step - fy) + bottom * fy) / (step * step);
}

constexpr int DX[4] = {0, 1, 0, -1};
constexpr int DY[4] = {-1, 0, 1, 0};
}  // namespace

const char* terrainName(const Terrain t) { return TERRAINS[static_cast<int>(t)].name; }

Terrain brush(const Brushes set, const int index) {
  return set == Brushes::City ? CITY[index] : static_cast<Terrain>(index);
}

const char* brushName(const Brushes set, const int index) {
  const Terrain t = brush(set, index);
  return set == Brushes::City && t == Terrain::Sea ? "Water" : terrainName(t);
}

void Map::generate(const uint32_t seed, const Brushes set) {
  if (set == Brushes::City) {
    generateCity(seed);
  } else {
    generateLand(seed);
  }
}

// A city on the water: uneven streets, towers in the middle, homes around them,
// works and a port by the shore, and one railway across it all.
void Map::generateCity(const uint32_t seed) {
  Random rng(seed);
  const uint32_t shoreSeed = rng.next();
  const uint32_t useSeed = rng.next();
  const bool top = rng.below(2) == 0;  // which side the water is on
  const int centerX = 12 + rng.below(W - 24);
  const int centerY = top ? 11 + rng.below(3) : 6 + rng.below(3);

  int shore[W];
  for (int x = 0; x < W; ++x) shore[x] = 2 + noiseAt(shoreSeed, x, 0, 8) * 4 / 255;
  auto fromShore = [&](const int x, const int y) { return (top ? y : H - 1 - y) - shore[x]; };

  bool acrossAt[H] = {};
  bool downAt[W] = {};
  for (int y = 2 + rng.below(2); y < H; y += 3 + rng.below(2)) acrossAt[y] = true;
  for (int x = 1 + rng.below(3); x < W; x += 3 + rng.below(3)) downAt[x] = true;

  for (int y = 0; y < H; ++y) {
    for (int x = 0; x < W; ++x) {
      const int land = fromShore(x, y);
      if (land < 0) {
        tiles[y][x] = Terrain::Sea;
        continue;
      }
      const int dx = x - centerX;
      const int dy = (y - centerY) * 2;  // the map is wide, so the middle is too
      const int far = dx * dx + dy * dy;
      const int use = noiseAt(useSeed, x, y, 4);
      const bool edge = far > 420;
      if (acrossAt[y] || downAt[x]) {
        tiles[y][x] = edge && use < 120 ? Terrain::Plains : Terrain::Street;
      } else if (far < 60) {
        tiles[y][x] = use > 200 ? Terrain::Park : Terrain::Towers;
      } else if (land < 2 && use > 110) {
        tiles[y][x] = use > 150 ? Terrain::Port : Terrain::Works;
      } else if (use > 185) {
        tiles[y][x] = Terrain::Park;
      } else if (use < 62) {
        tiles[y][x] = edge ? Terrain::Domes : Terrain::Works;
      } else {
        tiles[y][x] = edge && use < 120 ? Terrain::Plains : Terrain::Homes;
      }
    }
  }
  // The railway keeps to one row and crosses the streets.
  int railY = centerY + (top ? 3 : -3);
  while (railY > 0 && railY < H - 1 && acrossAt[railY]) railY += top ? 1 : -1;
  for (int x = 0; x < W; ++x) {
    if (tiles[railY][x] != Terrain::Sea) tiles[railY][x] = Terrain::Rail;
  }
}

void Map::generateLand(const uint32_t seed) {
  Random rng(seed);
  const uint32_t landSeed = rng.next();
  const uint32_t detailSeed = rng.next();
  const uint32_t rainSeed = rng.next();
  int height[H][W];
  std::vector<int> sorted;
  sorted.reserve(W * H);
  for (int y = 0; y < H; ++y) {
    for (int x = 0; x < W; ++x) {
      const int edge = std::min({x, y * 2, W - 1 - x, (H - 1 - y) * 2});
      const int falloff = edge < 8 ? (8 - edge) * (8 - edge) * 4 : 0;  // sea around the edge
      height[y][x] = (noiseAt(landSeed, x, y, 9) * 3 + noiseAt(detailSeed, x, y, 4) * 2) / 5 - falloff;
      sorted.push_back(height[y][x]);
    }
  }
  // Heights by rank, so every seed gives about the same share of sea and peaks.
  std::sort(sorted.begin(), sorted.end());
  auto level = [&](const int percent) { return sorted[sorted.size() * percent / 100]; };
  const int sea = level(45);
  const int hills = level(83);
  const int peaks = level(92);

  for (int y = 0; y < H; ++y) {
    for (int x = 0; x < W; ++x) {
      const int h = height[y][x];
      const int rain = noiseAt(rainSeed, x, y, 7);
      Terrain t = Terrain::Plains;
      if (h < sea) {
        t = Terrain::Sea;
      } else if (h >= peaks) {
        t = Terrain::Mountains;
      } else if (h >= hills) {
        t = Terrain::Hills;
      } else if (rain > 140) {
        t = h < sea + 8 && rain > 165 ? Terrain::Swamp : Terrain::Forest;
      } else if (rain < 80) {
        t = Terrain::Desert;
      }
      tiles[y][x] = t;
    }
  }

  // Rivers: from high ground, step to the lowest unused neighbour until the sea.
  int made = 0;
  for (int attempt = 0; attempt < 60 && made < 4; ++attempt) {
    int x = rng.below(W);
    int y = rng.below(H);
    if (tiles[y][x] != Terrain::Hills) continue;
    std::vector<std::pair<int, int>> path;
    bool used[H][W] = {};
    bool reached = false;
    while (path.size() < 40) {
      path.emplace_back(x, y);
      used[y][x] = true;
      int best = -1;
      for (int d = 0; d < 4; ++d) {
        const int nx = x + DX[d];
        const int ny = y + DY[d];
        if (!inside(nx, ny) || used[ny][nx]) continue;
        if (best < 0 || height[ny][nx] < height[y + DY[best]][x + DX[best]]) best = d;
      }
      if (best < 0) break;
      x += DX[best];
      y += DY[best];
      if (tiles[y][x] == Terrain::Sea || tiles[y][x] == Terrain::River) {
        reached = true;
        break;
      }
    }
    if (!reached || path.size() < 4) continue;
    for (const auto& [px, py] : path) tiles[py][px] = Terrain::River;
    ++made;
  }
}

const Pin* Map::pinAt(const int x, const int y) const {
  for (const auto& pin : pins) {
    if (pin.x == x && pin.y == y) return &pin;
  }
  return nullptr;
}

const Pin* Map::pinOf(const std::string_view place) const {
  for (const auto& pin : pins) {
    if (sameName(pin.place, place)) return &pin;
  }
  return nullptr;
}

bool Map::setPin(const std::string_view place, const int x, const int y) {
  if (!inside(x, y) || place.empty()) return false;
  const Pin* there = pinAt(x, y);
  if (there) return sameName(there->place, place);
  const std::string name(place);
  if (!pinOf(name) && pins.size() >= MAX_PINS) return false;
  removePin(name);
  pins.push_back(Pin{static_cast<uint8_t>(x), static_cast<uint8_t>(y), name});
  return true;
}

void Map::removePin(const std::string_view place) {
  for (auto it = pins.begin(); it != pins.end(); ++it) {
    if (sameName(it->place, place)) {
      pins.erase(it);
      return;
    }
  }
}

std::string Map::toText() const {
  std::string out;
  out.reserve((W + 1) * H + pins.size() * (MAX_NAME + 10));
  for (const auto& row : tiles) {
    for (const Terrain t : row) out.push_back(TERRAINS[static_cast<int>(t)].code);
    out.push_back('\n');
  }
  for (const auto& pin : pins) {
    out += "@ " + std::to_string(pin.x) + " " + std::to_string(pin.y) + " " + pin.place + "\n";
  }
  return out;
}

bool Map::fromText(const std::string_view text) {
  Map next;
  int row = 0;
  size_t pos = 0;
  while (pos < text.size()) {
    const size_t end = std::min(text.find('\n', pos), text.size());
    std::string_view line = text.substr(pos, end - pos);
    pos = end + 1;
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (row < H) {
      if (line.size() != static_cast<size_t>(W)) return false;
      for (int x = 0; x < W; ++x) {
        if (!terrainFrom(line[x], next.tiles[row][x])) return false;
      }
      ++row;
      continue;
    }
    if (line.size() < 2 || line[0] != '@') continue;
    const std::string copy(line);
    int x = 0;
    int y = 0;
    int used = 0;
    if (sscanf(copy.c_str(), "@ %d %d %n", &x, &y, &used) < 2 || used <= 0) continue;
    next.setPin(copy.substr(used), x, y);
  }
  if (row != H) return false;
  *this = std::move(next);
  return true;
}

// --- Art -----------------------------------------------------------------------
// Everything is drawn from filled rectangles in 1/12 cell steps, so the same
// tile reads well at 7 px (preview), 12 px (Terminal 002) and 19 px (X4 Pro).

namespace {
// A filled peak: rows widen towards the bottom. Hollow peaks keep a white core.
void peak(Ink& ink, const int cx, const int top, const int height, const int slope2, const bool snow) {
  for (int i = 0; i < height; ++i) {
    const int half = (i * slope2) / 2;
    ink.fill(cx - half, top + i, 1, 1, true);
    ink.fill(cx + half, top + i, 1, 1, true);
    // The right side is in shade, except the snow near the top.
    if (half > 1 && (!snow || i > height / 3)) ink.fill(cx + half / 3, top + i, half - half / 3, 1, true);
  }
}
}  // namespace

void drawTile(Ink& ink, const Map& map, const int col, const int row, const int x, const int y, const int cell) {
  const Terrain t = map.tiles[row][col];
  const int u = std::max(1, cell / 12);
  const int cx = x + cell / 2;
  const int cy = y + cell / 2;
  const bool even = ((col * 7 + row * 5) & 3) == 0;
  ink.fill(x, y, cell, cell, false);

  auto at = [&](const int dx, const int dy) {
    return Map::inside(col + dx, row + dy) ? map.tiles[row + dy][col + dx] : t;
  };

  switch (t) {
    case Terrain::Sea: {
      if (((col + row * 2) % 5) == 0 && cell >= 9) {  // a small wave
        ink.fill(cx - cell / 4, cy, cell / 4, u, true);
        ink.fill(cx, cy - u, cell / 4, u, true);
      }
      // Coast: a solid line on the land side, and a dotted one out at sea.
      const int line = std::max(1, cell / 9);
      for (int d = 0; d < 4; ++d) {
        if (at(DX[d], DY[d]) == Terrain::Sea) continue;
        const int off = d == 1 || d == 2 ? cell - line : 0;
        const bool vertical = d == 1 || d == 3;
        ink.fill(vertical ? x + off : x, vertical ? y : y + off, vertical ? line : cell, vertical ? cell : line, true);
        if (cell < 9) continue;
        const int far = d == 1 || d == 2 ? cell - 3 * line - u : 3 * line;
        for (int i = u; i < cell; i += 3 * u + 1) {
          ink.fill(vertical ? x + far : x + i, vertical ? y + i : y + far, u, u, true);
        }
      }
      break;
    }
    case Terrain::Plains:
      if (even && cell >= 9) {  // a tuft of grass
        ink.fill(cx - 2 * u, cy, u, 2 * u, true);
        ink.fill(cx, cy - u, u, 3 * u, true);
        ink.fill(cx + 2 * u, cy, u, 2 * u, true);
      }
      break;
    case Terrain::Forest: {
      const int r = std::max(1, cell * 3 / 10);
      const int shift = (row & 1) ? cell / 8 : -cell / 8;
      for (int dy = -r; dy <= r; ++dy) {  // round crown on a trunk
        int half = r;
        while (half * half + dy * dy > r * r + r / 2) --half;
        ink.fill(cx + shift - half, cy - cell / 8 + dy, 2 * half + 1, 1, true);
      }
      if (cell >= 9) {
        ink.fill(cx + shift - r / 2, cy - cell / 8 - r / 2, u, u, false);
        ink.fill(cx + shift, cy - cell / 8 + r, u, std::max(1, cell / 5), true);
      }
      break;
    }
    case Terrain::Hills: {
      const int r = std::max(2, cell * 4 / 10);
      for (int dx = -r; dx <= r; ++dx) {
        const int h = (r * r - dx * dx) / (r + r / 2 + 1);
        ink.fill(cx + dx, y + cell * 3 / 4 - h, 1, std::max(1, u), true);
      }
      break;
    }
    case Terrain::Mountains: {
      const int height = cell - std::max(1, cell / 8);
      peak(ink, cx, y + (cell - height) / 2, height, 1, cell >= 9);
      break;
    }
    case Terrain::Desert:
      for (int i = 0; i < 3; ++i) {
        ink.fill(x + cell * (1 + 2 * i) / 6, y + cell * (i == 1 ? 3 : 1) / 4, u, u, true);
      }
      break;
    case Terrain::Swamp:
      ink.fill(x + cell / 6, y + cell * 3 / 4, cell * 2 / 3, u, true);
      ink.fill(x + cell / 3, y + cell / 4, u, cell / 2, true);
      ink.fill(x + cell * 2 / 3, y + cell * 5 / 12, u, cell / 3, true);
      break;
    case Terrain::Homes: {
      // Two small houses: a filled roof on hollow walls.
      const int w = std::max(3, cell * 5 / 12);
      const int roof = std::max(1, cell / 6);
      const int wall = std::max(1, cell / 5);
      for (int i = 0; i < (cell >= 9 ? 2 : 1); ++i) {
        const int left = cell >= 9 ? x + cell / 12 + i * (cell / 2) : cx - w / 2;
        const int base = cell >= 9 ? y + cell * (i == 0 ? 6 : 11) / 12 : cy + wall;
        for (int r = 0; r < roof; ++r) {
          const int in = (roof - 1 - r) * w / (2 * roof);
          ink.fill(left + in, base - wall - roof + r, w - 2 * in, 1, true);
        }
        ink.fill(left, base - wall, w, wall, true);
        if (cell >= 9) ink.fill(left + u, base - wall, w - 2 * u, wall - u, false);
      }
      break;
    }
    case Terrain::Towers: {
      // A tall lit block beside a lower dark one, higher on some tiles.
      const int w = std::max(2, cell * 5 / 12);
      const int high = cell * (even ? 11 : 9) / 12;
      const int low = cell * (even ? 6 : 7) / 12;
      const int base = y + cell - std::max(1, cell / 12);
      ink.fill(x + cell / 12, base - high, w, high, true);
      ink.fill(x + cell - cell / 12 - w, base - low, w, low, true);
      if (cell >= 9) {
        for (int wy = base - high + 2 * u; wy < base - u; wy += 2 * u) {
          ink.fill(x + cell / 12 + u, wy, w - 2 * u, u, false);  // windows
        }
      }
      break;
    }
    case Terrain::Domes: {
      const int r = std::max(2, cell * 5 / 12);
      const int base = y + cell * 9 / 12;
      for (int dy = 0; dy <= r; ++dy) {
        int half = r;
        while (half * half + dy * dy > r * r + r / 2) --half;
        ink.fill(cx - half, base - dy, 2 * half + 1, 1, true);
        // Hollow, with a rib in the middle.
        if (cell >= 9 && dy > 0 && dy < r - u && half > u) {
          ink.fill(cx - half + u + 1, base - dy, half - u - 1, 1, false);
          ink.fill(cx + u, base - dy, half - u, 1, false);
        }
      }
      break;
    }
    case Terrain::Works: {
      // A saw-tooth roof and a chimney.
      const int base = y + cell * 11 / 12;
      const int wall = std::max(2, cell / 3);
      ink.fill(x + cell / 12, base - wall, cell * 10 / 12, wall, true);
      ink.fill(x + cell * 2 / 12, y + cell / 12, std::max(1, cell / 6), cell * 7 / 12, true);
      if (cell >= 9) {
        const int tooth = cell / 4;
        for (int i = 0; i < 2; ++i) {
          for (int r = 0; r < tooth; ++r) {
            ink.fill(x + cell * 5 / 12 + i * tooth, base - wall - tooth + r, r + 1, 1, true);
          }
        }
        ink.fill(x + cell / 2, base - wall + u, cell / 4, std::max(1, u), false);
      }
      break;
    }
    case Terrain::Park:
      // Small round bushes, lighter than a forest.
      for (int i = 0; i < 3; ++i) {
        const int r = std::max(1, cell / 8);
        const int bx = x + cell * (i == 0 ? 3 : i == 1 ? 9 : 6) / 12;
        const int by = y + cell * (i == 2 ? 9 : 4) / 12;
        ink.fill(bx - r, by - r / 2, 2 * r + 1, r + 1, true);
        ink.fill(bx - r / 2, by - r, r + 1, 2 * r + 1, true);
        if (cell < 9) break;
        ink.fill(bx, by, u, u, false);
      }
      break;
    case Terrain::Port: {
      // A landing pad for ships of any kind: a ring with a cross.
      const int r = std::max(2, cell * 5 / 12);
      for (int dy = -r; dy <= r; ++dy) {
        int half = r;
        while (half * half + dy * dy > r * r + r / 2) --half;
        ink.fill(cx - half, cy + dy, 2 * half + 1, 1, true);
      }
      if (cell >= 9) {
        const int in = r - u;
        for (int dy = -in; dy <= in; ++dy) {
          int half = in;
          while (half * half + dy * dy > in * in + in / 2) --half;
          ink.fill(cx - half, cy + dy, 2 * half + 1, 1, false);
        }
        const int arm = std::max(2, cell / 5);
        ink.fill(cx - arm, cy - u / 2, 2 * arm + 1, u, true);
        ink.fill(cx - u / 2, cy - arm, u, 2 * arm + 1, true);
      }
      break;
    }
    case Terrain::Street: {
      // Two kerbs with open ground between them; crossings stay open.
      const int w = std::max(3, cell * 5 / 12);
      const int lo = -w / 2;
      const int line = std::max(1, u);
      bool open[4];
      bool any = false;
      for (int d = 0; d < 4; ++d) {
        open[d] = Map::inside(col + DX[d], row + DY[d]) && at(DX[d], DY[d]) == t;
        any |= open[d];
      }
      if (!any) open[1] = open[3] = true;
      for (int d = 0; d < 4; ++d) {
        const bool vertical = d == 0 || d == 2;
        if (!open[d]) {  // close this side of the middle
          const int off = d == 1 || d == 2 ? lo + w - line : lo;
          ink.fill(vertical ? cx + lo : cx + off, vertical ? cy + off : cy + lo, vertical ? w : line,
                   vertical ? line : w, true);
          continue;
        }
        const int from = d == 0 ? y : d == 3 ? x : (d == 2 ? cy : cx) + lo + w;
        const int to = d == 0 ? cy + lo : d == 3 ? cx + lo : d == 2 ? y + cell : x + cell;
        if (to <= from) continue;
        for (const int side : {lo, lo + w - line}) {
          ink.fill(vertical ? cx + side : from, vertical ? from : cy + side, vertical ? line : to - from,
                   vertical ? to - from : line, true);
        }
      }
      break;
    }
    case Terrain::Rail: {
      // One line with sleepers across it.
      const bool yard = at(0, -1) == t && at(0, 1) == t && at(-1, 0) == t && at(1, 0) == t;  // tracks side by side
      const bool up = !yard && at(0, -1) == t && row > 0;
      const bool down = !yard && at(0, 1) == t && row < Map::H - 1;
      const bool side = (at(-1, 0) == t && col > 0) || (at(1, 0) == t && col < Map::W - 1);
      const int tie = std::max(1, cell / 4);
      const int gap = std::max(2, cell / 4);
      if (side || !(up || down)) {
        ink.fill(x, cy - u / 2, cell, u, true);
        for (int i = gap / 2; i < cell; i += gap) ink.fill(x + i, cy - tie, std::max(1, u), 2 * tie + 1, true);
      }
      if (up || down) {
        const int from = up ? y : cy;
        const int to = down ? y + cell : cy;
        ink.fill(cx - u / 2, from, u, to - from, true);
        for (int i = from + gap / 2; i < to; i += gap) ink.fill(cx - tie, i, 2 * tie + 1, std::max(1, u), true);
      }
      break;
    }
    case Terrain::River:
    case Terrain::Road: {
      // Arms towards matching neighbours join tiles into one line.
      const bool river = t == Terrain::River;
      const int w = std::max(1, river ? cell / 4 : cell / 6);
      auto dash = [&](const int dx, const int dy, const int dw, const int dh) {
        if (river || cell < 9) {
          ink.fill(dx, dy, dw, dh, true);
          return;
        }
        const bool across = dw > dh;
        for (int i = 0; i < (across ? dw : dh); i += 4 * u) {
          const int run = std::min(2 * u + 1, (across ? dw : dh) - i);
          ink.fill(across ? dx + i : dx, across ? dy : dy + i, across ? run : dw, across ? dh : run, true);
        }
      };
      ink.fill(cx - w / 2, cy - w / 2, w, w, true);
      for (int d = 0; d < 4; ++d) {
        if (!Map::inside(col + DX[d], row + DY[d])) continue;
        const Terrain n = at(DX[d], DY[d]);
        if (n != t && !(river && n == Terrain::Sea)) continue;
        if (d == 0) dash(cx - w / 2, y, w, cy - y);
        if (d == 1) dash(cx, cy - w / 2, x + cell - cx, w);
        if (d == 2) dash(cx - w / 2, cy, w, y + cell - cy);
        if (d == 3) dash(x, cy - w / 2, cx - x, w);
      }
      break;
    }
  }
}

void drawMap(Ink& ink, const Map& map, const int x, const int y, const int cell) {
  for (int row = 0; row < Map::H; ++row) {
    for (int col = 0; col < Map::W; ++col) drawTile(ink, map, col, row, x + col * cell, y + row * cell, cell);
  }
  for (const auto& pin : map.pins) {
    drawPin(ink, x + pin.x * cell + cell / 2, y + pin.y * cell + cell / 2, std::max(2, cell * 5 / 12));
  }
}

void drawPin(Ink& ink, const int centerX, const int centerY, const int radius) {
  auto disc = [&](const int r, const bool black) {
    for (int dy = -r; dy <= r; ++dy) {
      int half = r;
      while (half * half + dy * dy > r * r + r / 2) --half;
      ink.fill(centerX - half, centerY + dy, 2 * half + 1, 1, black);
    }
  };
  disc(radius + 2, false);
  disc(radius, true);
  if (radius >= 4) {
    disc(radius - 2, false);
    disc(std::max(1, radius / 3), true);
  }
}

}  // namespace world
