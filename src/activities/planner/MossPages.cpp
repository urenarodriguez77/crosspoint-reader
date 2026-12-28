#include "MossPages.h"

#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {
// page-NNN.md -> NNN, or -1.
int pageNumber(const char* name) {
  int n = -1;
  char tail[4] = {0};
  if (sscanf(name, "page-%3d.%3s", &n, tail) == 2 && strcmp(tail, "md") == 0) return n;
  return -1;
}

std::string titleOf(const std::string& path, const char* fileName) {
  HalFile file;
  std::string title;
  if (Storage.openFileForRead("MOSS", path, file)) {
    char buf[64];
    const int n = file.read(buf, sizeof(buf) - 1);
    file.close();
    if (n > 0) {
      buf[n] = '\0';
      const char* p = buf;
      while (*p == '#' || *p == ' ' || *p == '\n' || *p == '\r') ++p;
      const char* end = strchr(p, '\n');
      title.assign(p, end ? static_cast<size_t>(end - p) : strlen(p));
      while (!title.empty() && (title.back() == '\r' || title.back() == ' ')) title.pop_back();
    }
  }
  if (title.empty()) {
    title = fileName;
    if (title.size() > 3) title.resize(title.size() - 3);  // drop ".md"
  }
  return title;
}
}  // namespace

void MossPages::list(std::vector<MossPage>& out) {
  out.clear();
  HalFile root = Storage.open(DIR);
  if (!root || !root.isDirectory()) return;
  std::vector<std::pair<int, std::string>> found;
  char name[64];
  for (auto file = root.openNextFile(); file; file = root.openNextFile()) {
    if (file.isDirectory()) continue;
    file.getName(name, sizeof(name));
    const int n = pageNumber(name);
    if (n >= 0 && found.size() < MAX_PAGES) found.emplace_back(n, name);
  }
  root.close();
  std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  out.reserve(found.size());
  for (const auto& f : found) {
    MossPage page;
    page.path = std::string(DIR) + "/" + f.second;
    page.title = titleOf(page.path, f.second.c_str());
    out.push_back(std::move(page));
  }
}

std::string MossPages::nextPath() {
  std::vector<MossPage> pages;
  list(pages);
  int highest = 0;
  for (const auto& p : pages) {
    const int n = pageNumber(p.path.c_str() + strlen(DIR) + 1);
    highest = std::max(highest, n);
  }
  if (highest >= static_cast<int>(MAX_PAGES)) return "";
  char path[40];
  snprintf(path, sizeof(path), "%s/page-%03d.md", DIR, highest + 1);
  return path;
}

std::string MossPages::freePath(const std::string& path) {
  if (path.starts_with(std::string(DIR) + "/")) return nextPath();
  const std::string stem = path.substr(0, path.rfind('.'));
  for (int n = 2; n <= static_cast<int>(MAX_PAGES); ++n) {
    std::string free = stem + " (" + std::to_string(n) + ").md";
    if (!Storage.exists(free.c_str())) return free;
  }
  return "";
}

bool MossPages::load(const std::string& path, std::string& text, bool& isNew) {
  text.clear();
  // Power lost in the middle of a save can leave only the backup.
  const std::string backup = path + ".bak";
  if (!Storage.exists(path.c_str()) && Storage.exists(backup.c_str())) Storage.rename(backup.c_str(), path.c_str());
  isNew = !Storage.exists(path.c_str());
  if (isNew) return true;
  if (Storage.readFileToString("MOSS", path, MAX_BYTES, text)) return true;
  // readFileToString refuses empty files; those are fine to open.
  HalFile file;
  const bool empty = Storage.openFileForRead("MOSS", path, file) && file.fileSize() == 0;
  if (file) file.close();
  return empty;
}

bool MossPages::save(const std::string& path, const std::string& text) {
  if (!Storage.ensureDirectoryExists(DIR)) {
    LOG_ERR("MOSS", "Could not create %s", DIR);
    return false;
  }
  if (!Storage.writeFile(path.c_str(), String(text.c_str()))) {
    LOG_ERR("MOSS", "Could not write %s", path.c_str());
    return false;
  }
  return true;
}
