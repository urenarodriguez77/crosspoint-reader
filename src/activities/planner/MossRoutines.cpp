#include "MossRoutines.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <TrustedTime.h>

#include <algorithm>
#include <ctime>

namespace {
constexpr size_t MAX_FILE_BYTES = 32 * 1024;
// Longest line: date, two names of MAX_TEXT, two tabs, newline.
constexpr size_t MAX_LOG_BYTES = MossRoutines::MAX_LOG_LINES * (12 + 2 * MossRoutines::MAX_TEXT + 3);
// Clock readings before 2025 mean the clock was never set.
constexpr time_t MIN_VALID_EPOCH = 1735689600;

// False when the file exists but could not be read, so callers never write
// back a shortened copy over it.
bool readLines(const char* path, const size_t cap, std::vector<std::string>& lines) {
  lines.clear();
  std::string content;
  if (!Storage.exists(path)) return true;
  if (HalFile f = Storage.open(path)) {
    const size_t size = f.size();
    f.close();
    if (size == 0) return true;
  }
  if (!Storage.readFileToString("MOSS", path, cap, content)) {
    LOG_ERR("MOSS", "Could not read %s", path);
    return false;
  }
  size_t pos = 0;
  while (pos < content.size()) {
    size_t end = content.find('\n', pos);
    if (end == std::string::npos) end = content.size();
    std::string line = content.substr(pos, end - pos);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (!line.empty()) lines.push_back(std::move(line));
    pos = end + 1;
  }
  return true;
}

bool writeLines(const char* path, const std::vector<std::string>& lines, const size_t from = 0) {
  if (!Storage.ensureDirectoryExists(MossRoutines::DIR)) return false;
  String out;
  for (size_t i = from; i < lines.size(); ++i) {
    out += lines[i].c_str();
    out += '\n';
  }
  if (!Storage.writeFile(path, out)) {
    LOG_ERR("MOSS", "Could not write %s", path);
    return false;
  }
  return true;
}

bool writeLog(const std::vector<std::string>& lines) {
  const size_t from = lines.size() > MossRoutines::MAX_LOG_LINES ? lines.size() - MossRoutines::MAX_LOG_LINES : 0;
  return writeLines(MossRoutines::LOG_PATH, lines, from);
}
}  // namespace

std::string MossRoutines::clean(std::string text) {
  for (auto& c : text) {
    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
  }
  const size_t start = text.find_first_not_of(' ');
  if (start == std::string::npos) return "";
  text = text.substr(start, text.find_last_not_of(' ') - start + 1);
  if (text.size() > MAX_TEXT) text.resize(MAX_TEXT);
  if (text[0] == '#') text.erase(0, 1);  // a step can't look like a heading
  return text;
}

void MossRoutines::load(std::vector<MossRoutine>& out) {
  out.clear();
  if (!Storage.exists(PATH)) {
    out.push_back({"Morning", {"Drink a glass of water", "Take meds", "Pick today's Top 3"}});
    out.push_back({"Evening", {"Tidy the desk", "Charge devices", "Brain dump before bed"}});
    return;
  }
  std::vector<std::string> lines;
  readLines(PATH, MAX_FILE_BYTES, lines);
  for (auto& line : lines) {
    if (line[0] == '#') {
      std::string name = clean(line.substr(1));
      if (!name.empty() && out.size() < MAX_ROUTINES) out.push_back({std::move(name), {}});
    } else if (!out.empty()) {
      // "- step" and "- [ ] step" from a Markdown editor read as plain steps.
      size_t skip = 0;
      if (line.compare(0, 2, "- ") == 0) skip = 2;
      if (line.compare(skip, 4, "[ ] ") == 0 || line.compare(skip, 4, "[x] ") == 0) skip += 4;
      std::string step = clean(line.substr(skip));
      if (!step.empty() && out.back().steps.size() < MAX_STEPS) out.back().steps.push_back(std::move(step));
    }
  }
}

bool MossRoutines::save(const std::vector<MossRoutine>& routines) {
  std::vector<std::string> lines;
  for (const auto& r : routines) {
    lines.push_back("# " + r.name);
    for (const auto& s : r.steps) lines.push_back(s);
  }
  return writeLines(PATH, lines);
}

std::string MossRoutines::today() {
  time_t now = time(nullptr);
  if (now < MIN_VALID_EPOCH) now = static_cast<time_t>(trustedtime::trustedNow());
  if (now < MIN_VALID_EPOCH) return "no-date";
  tm local{};
  localtime_r(&now, &local);  // the timezone from Settings is applied at boot
  char out[16];
  strftime(out, sizeof(out), "%Y-%m-%d", &local);
  return out;
}

std::string MossRoutines::key(const std::string& routine, const std::string& step) { return routine + "\t" + step; }

void MossRoutines::loadChecks(const std::string& day, std::vector<std::string>& keys) {
  keys.clear();
  const std::string prefix = day + "\t";
  std::vector<std::string> lines;
  readLines(LOG_PATH, MAX_LOG_BYTES, lines);
  for (auto& line : lines) {
    if (line.compare(0, prefix.size(), prefix) == 0) keys.push_back(line.substr(prefix.size()));
  }
}

bool MossRoutines::setChecked(const std::string& day, const std::string& routine, const std::string& step,
                              const bool checked) {
  std::vector<std::string> lines;
  if (!readLines(LOG_PATH, MAX_LOG_BYTES, lines)) return false;
  const std::string line = day + "\t" + key(routine, step);
  const auto it = std::find(lines.begin(), lines.end(), line);
  if (checked == (it != lines.end())) return true;
  if (checked) {
    lines.push_back(line);
  } else {
    lines.erase(it);
  }
  return writeLog(lines);
}

bool MossRoutines::clearRoutine(const std::string& day, const std::string& routine) {
  std::vector<std::string> lines;
  if (!readLines(LOG_PATH, MAX_LOG_BYTES, lines)) return false;
  const std::string prefix = day + "\t" + routine + "\t";
  lines.erase(std::remove_if(lines.begin(), lines.end(),
                             [&](const std::string& l) { return l.compare(0, prefix.size(), prefix) == 0; }),
              lines.end());
  return writeLog(lines);
}
