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
    out += "\n";
  }
  if (!Storage.writeFile(PATH, out)) {
    LOG_ERR("MOSS", "Could not write %s", PATH);
    return false;
  }
  return true;
}
