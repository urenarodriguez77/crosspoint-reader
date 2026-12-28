#pragma once

#include <string>
#include <vector>

// Three-way merge for Moss's one-item-per-line files (tasks.txt, inbox.txt).
// `base` is the file as it was after the last sync; `local` and `remote` are
// the two edited copies. Lines are matched by key, so a task checked off on one
// side and pinned on the other is still one task.
namespace mossmerge {

inline std::vector<std::string> splitLines(const std::string& text) {
  std::vector<std::string> lines;
  size_t pos = 0;
  while (pos < text.size()) {
    size_t end = text.find('\n', pos);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(pos, end - pos);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (!line.empty()) lines.push_back(std::move(line));
    pos = end + 1;
  }
  return lines;
}

// Task text without "[ ] " / "[x] " in front or " #topN" at the end.
inline std::string taskKey(const std::string& line) {
  size_t start = 0;
  if (line.size() >= 3 && line[0] == '[' && line[2] == ']') start = 3;
  size_t end = line.size();
  if (end >= start + 6 && line.compare(end - 6, 5, " #top") == 0) end -= 6;
  while (start < end && line[start] == ' ') ++start;
  while (end > start && line[end - 1] == ' ') --end;
  return line.substr(start, end - start);
}

inline std::string wholeLine(const std::string& line) { return line; }

// Both sides changed the same task: take "done" from the side that changed it,
// and the Top 3 tag the same way. Local wins if both changed the same part.
inline std::string combineTask(const std::string& base, const std::string& local, const std::string& remote) {
  auto done = [](const std::string& s) { return s.size() >= 3 && s[0] == '[' && (s[1] == 'x' || s[1] == 'X'); };
  auto top = [](const std::string& s) {
    return s.size() >= 6 && s.compare(s.size() - 6, 5, " #top") == 0 ? s.back() : '0';
  };
  const bool d = done(local) != done(base) ? done(local) : done(remote);
  const char t = top(local) != top(base) ? top(local) : top(remote);
  std::string out = d ? "[x] " : "[ ] ";
  out += taskKey(local);
  if (t != '0') {
    out += " #top";
    out += t;
  }
  return out;
}

inline std::string keepLocal(const std::string&, const std::string& local, const std::string&) { return local; }

struct Keyed {
  std::vector<std::string> keys;
  std::vector<std::string> lines;
  // Index of `key`, or -1. Files hold at most a few hundred lines.
  int find(const std::string& key) const {
    for (size_t i = 0; i < keys.size(); ++i) {
      if (keys[i] == key) return static_cast<int>(i);
    }
    return -1;
  }
};

template <typename KeyFn>
Keyed keyed(const std::string& text, KeyFn keyOf) {
  Keyed out;
  for (auto& line : splitLines(text)) {
    std::string key = keyOf(line);
    if (out.find(key) >= 0) continue;  // keep the first of duplicate lines
    out.keys.push_back(std::move(key));
    out.lines.push_back(std::move(line));
  }
  return out;
}

// Keeps local order, then adds remote-only lines in remote order. A line one
// side changed wins over the unchanged copy; a line one side deleted goes away
// unless the other side changed it. When both changed a line, `combine`
// decides (base, local, remote).
template <typename KeyFn, typename CombineFn>
std::string merge(const std::string& base, const std::string& local, const std::string& remote, KeyFn keyOf,
                  CombineFn combine) {
  const Keyed b = keyed(base, keyOf);
  const Keyed l = keyed(local, keyOf);
  const Keyed r = keyed(remote, keyOf);
  std::string out;
  auto emit = [&out](const std::string& line) {
    out += line;
    out += '\n';
  };
  for (size_t i = 0; i < l.keys.size(); ++i) {
    const int bi = b.find(l.keys[i]);
    const int ri = r.find(l.keys[i]);
    const bool localSame = bi >= 0 && b.lines[bi] == l.lines[i];
    if (ri >= 0) {
      const bool remoteSame = bi >= 0 && b.lines[bi] == r.lines[ri];
      if (localSame || l.lines[i] == r.lines[ri]) {
        emit(r.lines[ri]);
      } else if (remoteSame) {
        emit(l.lines[i]);
      } else {
        emit(combine(bi >= 0 ? b.lines[bi] : l.lines[i], l.lines[i], r.lines[ri]));
      }
    } else if (!localSame) {
      emit(l.lines[i]);  // added here, or changed here and deleted there
    }
  }
  for (size_t i = 0; i < r.keys.size(); ++i) {
    if (l.find(r.keys[i]) >= 0) continue;
    const int bi = b.find(r.keys[i]);
    if (bi < 0 || b.lines[bi] != r.lines[i]) emit(r.lines[i]);  // added or changed there
  }
  return out;
}

}  // namespace mossmerge
