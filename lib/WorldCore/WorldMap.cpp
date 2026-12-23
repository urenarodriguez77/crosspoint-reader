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
constexpr TerrainInfo TERRAINS[TERRAIN_COUNT] = {{'~', "Sea"},   {'.', "Plains"}, {'T', "Forest"},
                                                 {'n', "Hills"}, {'^', "Peaks"},  {':', "Desert"},
                                                 {'%', "Swamp"}, {'=', "River"},  {'+', "Road"}};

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

void Map::generate(const uint32_t seed) {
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
