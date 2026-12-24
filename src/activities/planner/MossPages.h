#pragma once

#include <string>
#include <vector>

// Moss writing pages: plain-text Markdown files in /moss/writing, named
// page-001.md, page-002.md, ... so they open on any computer.
struct MossPage {
  std::string path;
  std::string title;  // first line of the page, or its file name
};

namespace MossPages {
constexpr const char* DIR = "/moss/writing";
constexpr size_t MAX_PAGES = 99;
constexpr size_t MAX_BYTES = 64 * 1024;

// Newest first.
void list(std::vector<MossPage>& out);
// Path for the next unused page number, or "" when all are taken.
std::string nextPath();
// A path for the same text next to a page that must be kept, or "".
std::string freePath(const std::string& path);
// isNew: there was no such file (or no card).
bool load(const std::string& path, std::string& text, bool& isNew);
bool save(const std::string& path, const std::string& text);
}  // namespace MossPages
