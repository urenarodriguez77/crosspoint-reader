#include "Editor.h"

#include <MossText.h>
#include <World.h>

#include <algorithm>

void Editor::open(std::string newText) {
  body = std::move(newText);
  at = body.size();
  top = 0;
  columnX = -1;
  wrap();
}

void Editor::wrap() {
  const Face& face = pageFace();
  const int room = width * 16;
  lines.clear();
  lines.push_back(0);
  int used = 0;
  size_t afterSpace = 0;  // where the line may break
  int usedAtSpace = 0;
  for (size_t i = 0; i < body.size();) {
    const size_t here = i;
    if (body[i] == '\n') {
      lines.push_back(static_cast<uint32_t>(++i));
      used = usedAtSpace = 0;
      afterSpace = i;
      continue;
    }
    used += face.advance(body, i);
    if (body[here] == ' ') {
      // Spaces may hang over the edge; the next word moves down.
      afterSpace = i;
      usedAtSpace = used;
      continue;
    }
    if (used <= room) continue;
    if (afterSpace > lines.back()) {
      lines.push_back(static_cast<uint32_t>(afterSpace));
      used -= usedAtSpace;
    } else {  // one word wider than the screen
      lines.push_back(static_cast<uint32_t>(here));
      used = 0;
      i = here;
      afterSpace = here;
    }
    usedAtSpace = 0;
  }
}

size_t Editor::lineOf(const size_t offset) const {
  return static_cast<size_t>(std::upper_bound(lines.begin(), lines.end(), offset) - lines.begin()) - 1;
}

// Last cursor position on a line.
size_t Editor::lineEnd(const size_t line) const {
  if (line + 1 >= lines.size()) return body.size();
  return MossText::prevChar(body, lines[line + 1]);
}

void Editor::moved() { columnX = -1; }

bool Editor::insert(const std::string_view s) {
  if (body.size() + s.size() > world::MAX_PAGE) return false;
  body.insert(at, s);
  at += s.size();
  wrap();
  moved();
  return true;
}

void Editor::backspace() {
  if (at == 0) return;
  const size_t from = MossText::prevChar(body, at);
  body.erase(from, at - from);
  at = from;
  wrap();
  moved();
}

void Editor::erase() {
  if (at >= body.size()) return;
  body.erase(at, MossText::nextChar(body, at) - at);
  wrap();
  moved();
}

void Editor::left() {
  at = MossText::prevChar(body, at);
  moved();
}

void Editor::right() {
  at = MossText::nextChar(body, at);
  moved();
}

void Editor::home() {
  at = lines[lineOf(at)];
  moved();
}

void Editor::end() {
  at = lineEnd(lineOf(at));
  moved();
}

void Editor::vertical(const int count) {
  const Face& face = pageFace();
  const auto line = static_cast<int>(lineOf(at));
  const std::string_view all(body);
  if (columnX < 0) columnX = face.width(all.substr(lines[line], at - lines[line]));
  const int target = std::clamp(line + count, 0, static_cast<int>(lines.size()) - 1);
  if (target == line) {
    at = count < 0 ? 0 : body.size();
    return;
  }
  const size_t stop = lineEnd(target);
  size_t i = lines[target];
  int used = 0;
  while (i < stop) {
    size_t next = i;
    const int step = face.advance(all, next);
    if (used + step / 2 > columnX * 16) break;
    used += step;
    i = next;
  }
  at = i;
}

void Editor::draw(Canvas& canvas, const int x, const int y, const int w, const int h) {
  if (w != width) {
    width = w;
    wrap();
  }
  const Face& face = pageFace();
  const int lineH = face.lineHeight();
  const auto rows = static_cast<size_t>(std::max(1, h / lineH));
  const size_t line = lineOf(at);
  if (line < top || line >= top + rows) {
    // Leave room to write before the text has to move again: moving it redraws
    // everything, and that is the slow part on e-ink.
    top = line < top ? line : line - std::min(line, rows / 2);
  }
  const std::string_view all(body);
  for (size_t row = 0; row < rows && top + row < lines.size(); ++row) {
    const size_t from = lines[top + row];
    size_t to = top + row + 1 < lines.size() ? lines[top + row + 1] : body.size();
    if (to > from && body[to - 1] == '\n') --to;
    const int lineY = y + static_cast<int>(row) * lineH;
    canvas.text(face, x, lineY, all.substr(from, to - from));
    if (top + row == line) {
      canvas.fill(x + std::min(w, face.width(all.substr(from, at - from))) - 1, lineY + 1, 2, lineH - 2, true);
    }
  }
}
