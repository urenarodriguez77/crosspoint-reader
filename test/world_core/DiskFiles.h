#pragma once

#include <filesystem>
#include <fstream>
#include <sstream>

#include "WorldCore/WorldStore.h"

// World files in a folder on the test computer.
class DiskFiles final : public world::Files {
 public:
  explicit DiskFiles(std::filesystem::path root) : root(std::move(root)) {}

  void list(const std::string& dir, const bool folders, std::vector<std::string>& out) override {
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(at(dir), ec)) {
      if (e.is_directory() == folders) out.push_back(e.path().filename().string());
    }
  }
  bool exists(const std::string& path) override { return std::filesystem::exists(at(path)); }
  size_t size(const std::string& path) override {
    std::error_code ec;
    const auto bytes = std::filesystem::file_size(at(path), ec);
    return ec ? 0 : static_cast<size_t>(bytes);
  }
  bool read(const std::string& path, const size_t cap, std::string& out) override {
    std::ifstream in(at(path), std::ios::binary);
    if (!in) return false;
    std::stringstream all;
    all << in.rdbuf();
    out = all.str().substr(0, cap);
    return true;
  }
  bool write(const std::string& path, const std::string& text) override {
    if (failWrites) return false;
    std::ofstream out(at(path), std::ios::binary);
    out << text;
    return static_cast<bool>(out);
  }
  bool makeDir(const std::string& path) override {
    std::filesystem::create_directories(at(path));
    return std::filesystem::is_directory(at(path));
  }
  bool move(const std::string& from, const std::string& to) override {
    std::error_code ec;
    if (fatNames && world::sameName(from, to)) return false;
    if (std::filesystem::exists(at(to))) return false;  // as SdFat does
    std::filesystem::rename(at(from), at(to), ec);
    return !ec;
  }

  bool failWrites = false;
  bool fatNames = false;  // refuse to rename to the same name in another case

 private:
  std::filesystem::path at(const std::string& path) const { return root / path.substr(1); }
  std::filesystem::path root;
};
