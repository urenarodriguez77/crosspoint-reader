#include "MossTaskStore.h"

#include <HalStorage.h>
#include <Logging.h>

namespace {
constexpr size_t MAX_FILE_BYTES = MossTaskStore::MAX_TASKS * (MossTaskStore::MAX_TEXT + 8);

void trim(std::string& s) {
  while (!s.empty() && (s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
  size_t start = 0;
  while (start < s.size() && (s[start] == ' ' || s[start] == '\t')) ++start;
  s.erase(0, start);
}

// Parses one line; returns false for blank lines.
bool parseLine(std::string line, MossTask& out) {
  trim(line);
  if (line.empty()) return false;
  out.done = false;
  if (line.size() >= 3 && line[0] == '[' && line[2] == ']') {
    out.done = line[1] == 'x' || line[1] == 'X';
    line.erase(0, 3);
    trim(line);
  } else if (line[0] == '-' || line[0] == '*') {
    line.erase(0, 1);
    trim(line);
  }
  out.top = 0;
  constexpr size_t TAG = sizeof(" #top1") - 1;
  if (line.size() > TAG && line.compare(line.size() - TAG, TAG - 1, " #top") == 0 && line.back() >= '1' &&
      line.back() <= '3') {
    out.top = static_cast<uint8_t>(line.back() - '0');
    line.resize(line.size() - TAG);
    trim(line);
  }
  if (line.empty()) return false;
  if (line.size() > MossTaskStore::MAX_TEXT) line.resize(MossTaskStore::MAX_TEXT);
  out.text = std::move(line);
  return true;
}
}  // namespace

void MossTaskStore::load(std::vector<MossTask>& tasks) {
  tasks.clear();
  if (!Storage.exists(PATH)) return;
  std::string content;
  if (!Storage.readFileToString("MOSS", PATH, MAX_FILE_BYTES, content)) {
    LOG_ERR("MOSS", "Could not read %s", PATH);
    return;
  }
  size_t pos = 0;
  while (pos < content.size() && tasks.size() < MAX_TASKS) {
    size_t end = content.find('\n', pos);
    if (end == std::string::npos) end = content.size();
    MossTask task;
    if (parseLine(content.substr(pos, end - pos), task)) tasks.push_back(std::move(task));
    pos = end + 1;
  }
  compactTop(tasks);
}

void MossTaskStore::compactTop(std::vector<MossTask>& tasks) {
  // First task in each slot keeps it, in slot order; duplicates drop out.
  int holder[TOP_SLOTS] = {-1, -1, -1};
  for (size_t i = 0; i < tasks.size(); ++i) {
    const uint8_t top = tasks[i].top;
    if (top >= 1 && top <= TOP_SLOTS && holder[top - 1] < 0) holder[top - 1] = static_cast<int>(i);
    tasks[i].top = 0;
  }
  uint8_t next = 1;
  for (const int i : holder) {
    if (i >= 0) tasks[i].top = next++;
  }
}

bool MossTaskStore::save(const std::vector<MossTask>& tasks) {
  if (!Storage.ensureDirectoryExists(DIR)) {
    LOG_ERR("MOSS", "Could not create %s", DIR);
    return false;
  }
  String out;
  for (const auto& task : tasks) {
    out += task.done ? "[x] " : "[ ] ";
    out += task.text.c_str();
    if (task.top > 0) {
      out += " #top";
      out += static_cast<char>('0' + task.top);
    }
    out += "\n";
  }
  if (!Storage.writeFile(PATH, out)) {
    LOG_ERR("MOSS", "Could not write %s", PATH);
    return false;
  }
  return true;
}

bool MossTaskStore::addTask(const std::string& text, const bool toTop) {
  std::vector<MossTask> tasks;
  load(tasks);
  if (tasks.size() >= MAX_TASKS) return false;
  MossTask task;
  task.text = text.size() > MAX_TEXT ? text.substr(0, MAX_TEXT) : text;
  if (toTop) {
    uint8_t pinned = 0;
    for (const auto& t : tasks) pinned += t.top > 0 ? 1 : 0;
    task.top = pinned < TOP_SLOTS ? static_cast<uint8_t>(pinned + 1) : TOP_SLOTS;
    for (auto& t : tasks) {
      if (t.top == task.top) t.top = 0;
    }
  }
  tasks.push_back(std::move(task));
  compactTop(tasks);
  return save(tasks);
}
