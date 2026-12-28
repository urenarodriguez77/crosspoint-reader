#include "MossWins.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <TrustedTime.h>

#include <algorithm>
#include <ctime>

#include "MossRoutines.h"

namespace {
constexpr size_t MAX_FILE_BYTES = MossWins::MAX_LINES * (MossWins::MAX_TEXT + 16);

std::string clean(std::string text) {
  for (auto& c : text) {
    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
  }
  const size_t start = text.find_first_not_of(' ');
  if (start == std::string::npos) return "";
  text = text.substr(start, text.find_last_not_of(' ') - start + 1);
  if (text.size() > MossWins::MAX_TEXT) text.resize(MossWins::MAX_TEXT);
  return text;
}

// False when the file exists but could not be read, so nothing overwrites it.
bool read(std::vector<MossWins::Win>& out) {
  out.clear();
  if (!Storage.exists(MossWins::PATH)) return true;
  if (HalFile f = Storage.open(MossWins::PATH)) {
    const size_t size = f.size();
    f.close();
    if (size == 0) return true;
  }
  std::string content;
  if (!Storage.readFileToString("MOSS", MossWins::PATH, MAX_FILE_BYTES, content)) {
    LOG_ERR("MOSS", "Could not read %s", MossWins::PATH);
    return false;
  }
  size_t pos = 0;
  while (pos < content.size()) {
    size_t end = content.find('\n', pos);
    if (end == std::string::npos) end = content.size();
    std::string line = content.substr(pos, end - pos);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const size_t tab = line.find('\t');
    if (tab != std::string::npos && tab + 1 < line.size()) {
      out.push_back({line.substr(0, tab), line.substr(tab + 1)});
    } else if (!line.empty()) {
      out.push_back({"no-date", clean(line)});  // a line typed in Drive without a date
    }
    pos = end + 1;
  }
  return true;
}
}  // namespace

std::string MossWins::dateDaysAgo(const int days) {
  constexpr time_t MIN_VALID_EPOCH = 1735689600;  // 2025-01-01: earlier means the clock was never set
  time_t now = time(nullptr);
  if (now < MIN_VALID_EPOCH) now = static_cast<time_t>(trustedtime::trustedNow());
  if (now < MIN_VALID_EPOCH) return "";
  const time_t t = now - static_cast<time_t>(days) * 86400;
  tm local{};
  localtime_r(&t, &local);
  char out[12];
  strftime(out, sizeof(out), "%Y-%m-%d", &local);
  return out;
}

void MossWins::load(std::vector<Win>& out) { read(out); }

bool MossWins::save(const std::vector<Win>& wins) {
  const size_t from = wins.size() > MAX_LINES ? wins.size() - MAX_LINES : 0;
  String out;
  for (size_t i = from; i < wins.size(); ++i) {
    out += wins[i].date.c_str();
    out += '\t';
    out += wins[i].text.c_str();
    out += '\n';
  }
  if (!Storage.ensureDirectoryExists("/moss") || !Storage.writeFile(PATH, out)) {
    LOG_ERR("MOSS", "Could not write %s", PATH);
    return false;
  }
  return true;
}

bool MossWins::add(const std::string& text) {
  const std::string t = clean(text);
  if (t.empty()) return false;
  std::vector<Win> wins;
  if (!read(wins)) return false;
  const std::string day = MossRoutines::today();
  for (const auto& w : wins) {
    if (w.date == day && w.text == t) return true;
  }
  wins.push_back({day, t});
  return save(wins);
}

bool MossWins::removeToday(const std::string& text) {
  const std::string t = clean(text);
  std::vector<Win> wins;
  if (!read(wins)) return false;
  const std::string day = MossRoutines::today();
  const auto it = std::find_if(wins.begin(), wins.end(), [&](const Win& w) { return w.date == day && w.text == t; });
  if (it == wins.end()) return true;
  wins.erase(it);
  return save(wins);
}
