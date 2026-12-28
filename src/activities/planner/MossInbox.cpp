#include "MossInbox.h"

#include <HalStorage.h>
#include <Logging.h>

#include "MossTaskStore.h"

namespace {
constexpr size_t MAX_FILE_BYTES = MossInbox::MAX_ITEMS * (MossInbox::MAX_TEXT + 2);

void clean(std::string& s) {
  for (auto& c : s) {
    if (c == '\n' || c == '\r' || c == '\t') c = ' ';
  }
  while (!s.empty() && s.back() == ' ') s.pop_back();
  size_t start = 0;
  while (start < s.size() && s[start] == ' ') ++start;
  s.erase(0, start);
  if (s.size() > MossInbox::MAX_TEXT) s.resize(MossInbox::MAX_TEXT);
}
}  // namespace

void MossInbox::load(std::vector<std::string>& items) {
  items.clear();
  std::string content;
  if (!Storage.exists(PATH) || !Storage.readFileToString("MOSS", PATH, MAX_FILE_BYTES, content)) return;
  size_t pos = 0;
  while (pos < content.size() && items.size() < MAX_ITEMS) {
    size_t end = content.find('\n', pos);
    if (end == std::string::npos) end = content.size();
    std::string line = content.substr(pos, end - pos);
    clean(line);
    if (!line.empty()) items.push_back(std::move(line));
    pos = end + 1;
  }
}

bool MossInbox::save(const std::vector<std::string>& items) {
  if (!Storage.ensureDirectoryExists(MossTaskStore::DIR)) return false;
  String out;
  for (const auto& item : items) {
    out += item.c_str();
    out += "\n";
  }
  if (!Storage.writeFile(PATH, out)) {
    LOG_ERR("MOSS", "Could not write %s", PATH);
    return false;
  }
  return true;
}

bool MossInbox::append(std::string text) {
  clean(text);
  if (text.empty()) return true;
  std::vector<std::string> items;
  load(items);
  if (items.size() >= MAX_ITEMS) return false;
  items.push_back(std::move(text));
  return save(items);
}
