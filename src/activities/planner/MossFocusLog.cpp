#include "MossFocusLog.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <TrustedTime.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

namespace {
constexpr const char* HEADER = "when,minutes,planned,finished,task\n";
constexpr size_t MAX_FILE_BYTES = 64 * 1024;

// UTC time of the block, or the uptime when the clock is unknown. Sync merges
// this file line by line, so each line needs to be different.
std::string stamp() {
  char out[32];
  const int64_t now = trustedtime::trustedNow();
  if (now > 0) {
    const time_t t = static_cast<time_t>(now);
    tm parts{};
    gmtime_r(&t, &parts);
    strftime(out, sizeof(out), "%Y-%m-%dT%H:%M:%SZ", &parts);
  } else {
    snprintf(out, sizeof(out), "uptime-%lu", static_cast<unsigned long>(millis()));
  }
  return out;
}

// Quotes the task for CSV.
std::string quoted(const std::string& text) {
  std::string out = "\"";
  for (const char c : text) {
    if (c == '\n' || c == '\r') continue;
    if (c == '"') out += '"';
    out += c;
  }
  out += '"';
  return out;
}
}  // namespace

bool MossFocusLog::append(const int minutes, const int planned, const bool finished, const std::string& task) {
  std::string content;
  if (Storage.exists(PATH)) Storage.readFileToString("MOSS", PATH, MAX_FILE_BYTES, content);
  if (content.empty()) content = HEADER;
  if (content.back() != '\n') content += '\n';
  char numbers[32];
  snprintf(numbers, sizeof(numbers), ",%d,%d,%d,", minutes, planned, finished ? 1 : 0);
  content += stamp() + numbers + quoted(task) + "\n";
  String out;
  out.reserve(content.size());
  out.concat(content.c_str(), content.size());
  if (!Storage.writeFile(PATH, out)) {
    LOG_ERR("MOSS", "Could not write %s", PATH);
    return false;
  }
  return true;
}

MossFocusLog::Stats MossFocusLog::load() {
  Stats s;
  std::string content;
  if (Storage.exists(PATH)) Storage.readFileToString("MOSS", PATH, MAX_FILE_BYTES, content);
  size_t pos = 0;
  while (pos < content.size()) {
    size_t end = content.find('\n', pos);
    if (end == std::string::npos) end = content.size();
    // Fields 2 and 4: minutes and finished. The header and bad lines read as 0.
    const char* p = content.c_str() + pos;
    const char* lineEnd = content.c_str() + end;
    const char* c1 = static_cast<const char*>(memchr(p, ',', lineEnd - p));
    if (c1) {
      char* after = nullptr;
      const long minutes = strtol(c1 + 1, &after, 10);
      const char* c2 = static_cast<const char*>(memchr(c1 + 1, ',', lineEnd - c1 - 1));
      const char* c3 = c2 ? static_cast<const char*>(memchr(c2 + 1, ',', lineEnd - c2 - 1)) : nullptr;
      if (after != c1 + 1 && minutes > 0 && minutes <= MAX_MINUTES) {
        const bool finished = c3 && c3[1] == '1';
        ++s.blocks;
        s.minutes += static_cast<int>(minutes);
        s.xp += xpFor(static_cast<int>(minutes), finished);
      }
    }
    pos = end + 1;
  }
  applyLevel(s);
  return s;
}
