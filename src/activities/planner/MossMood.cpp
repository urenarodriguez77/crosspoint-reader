#include "MossMood.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <TrustedTime.h>

#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace {
constexpr size_t MAX_FILE_BYTES = MossMood::MAX_LINES * 32;
constexpr time_t MIN_VALID_EPOCH = 1735689600;  // 2025-01-01: earlier means the clock was never set

time_t nowOrZero() {
  time_t now = time(nullptr);
  if (now < MIN_VALID_EPOCH) now = static_cast<time_t>(trustedtime::trustedNow());
  return now < MIN_VALID_EPOCH ? 0 : now;
}

// False when the file exists but could not be read.
bool readLines(std::vector<std::string>& lines) {
  lines.clear();
  if (!Storage.exists(MossMood::PATH)) return true;
  std::string content;
  if (HalFile f = Storage.open(MossMood::PATH)) {
    const size_t size = f.size();
    f.close();
    if (size == 0) return true;
  }
  if (!Storage.readFileToString("MOSS", MossMood::PATH, MAX_FILE_BYTES, content)) {
    LOG_ERR("MOSS", "Could not read %s", MossMood::PATH);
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

bool parse(const std::string& line, MossMood::Entry& out) {
  const size_t a = line.find('\t');
  const size_t b = a == std::string::npos ? a : line.find('\t', a + 1);
  if (b == std::string::npos) return false;
  out.when = line.substr(0, a);
  out.energy = atoi(line.c_str() + a + 1);
  out.mood = atoi(line.c_str() + b + 1);
  if (out.energy < 0 || out.energy > MossMood::LEVELS) out.energy = 0;
  if (out.mood < 0 || out.mood > MossMood::LEVELS) out.mood = 0;
  return out.energy > 0 || out.mood > 0;
}
}  // namespace

bool MossMood::append(const int energy, const int mood) {
  std::vector<std::string> lines;
  if (!readLines(lines)) return false;
  char when[24];
  const time_t now = nowOrZero();
  if (now > 0) {
    tm local{};
    localtime_r(&now, &local);  // the time zone from Settings is applied at boot
    strftime(when, sizeof(when), "%Y-%m-%d %H:%M", &local);
  } else {
    snprintf(when, sizeof(when), "no-date %lu", static_cast<unsigned long>(millis() / 1000));
  }
  char line[48];
  snprintf(line, sizeof(line), "%s\t%d\t%d", when, energy, mood);
  lines.emplace_back(line);
  const size_t from = lines.size() > MAX_LINES ? lines.size() - MAX_LINES : 0;
  String out;
  for (size_t i = from; i < lines.size(); ++i) {
    out += lines[i].c_str();
    out += '\n';
  }
  if (!Storage.ensureDirectoryExists("/moss") || !Storage.writeFile(PATH, out)) {
    LOG_ERR("MOSS", "Could not write %s", PATH);
    return false;
  }
  return true;
}

std::vector<MossMood::Entry> MossMood::recent(const size_t count) {
  std::vector<std::string> lines;
  readLines(lines);
  std::vector<Entry> out;
  for (size_t i = lines.size(); i-- > 0 && out.size() < count;) {
    Entry e;
    if (parse(lines[i], e)) out.push_back(std::move(e));
  }
  return out;
}

std::vector<MossMood::Day> MossMood::lastDays() {
  std::vector<Day> days;
  const time_t now = nowOrZero();
  if (now == 0) return days;  // no clock, no calendar
  static const char LETTERS[] = "SMTWTFS";
  for (int back = CHART_DAYS - 1; back >= 0; --back) {
    const time_t t = now - static_cast<time_t>(back) * 86400;
    tm local{};
    localtime_r(&t, &local);
    char date[12];
    strftime(date, sizeof(date), "%Y-%m-%d", &local);
    days.push_back({date, LETTERS[local.tm_wday % 7], 0, 0});
  }
  std::vector<std::string> lines;
  readLines(lines);
  int energyCount[CHART_DAYS] = {};
  int moodCount[CHART_DAYS] = {};
  for (const auto& line : lines) {
    Entry e;
    if (!parse(line, e)) continue;
    for (int d = 0; d < CHART_DAYS; ++d) {
      if (e.when.compare(0, 10, days[d].date) != 0) continue;
      if (e.energy > 0) {
        days[d].energy += static_cast<float>(e.energy);
        ++energyCount[d];
      }
      if (e.mood > 0) {
        days[d].mood += static_cast<float>(e.mood);
        ++moodCount[d];
      }
    }
  }
  for (int d = 0; d < CHART_DAYS; ++d) {
    if (energyCount[d] > 0) days[d].energy /= static_cast<float>(energyCount[d]);
    if (moodCount[d] > 0) days[d].mood /= static_cast<float>(moodCount[d]);
  }
  return days;
}
