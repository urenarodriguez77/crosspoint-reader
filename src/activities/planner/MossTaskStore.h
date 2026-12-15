#pragma once

#include <string>
#include <vector>

// Moss planner tasks, kept on the SD card as plain text so they can also be
// edited from a computer: one task per line, "[ ] text" or "[x] text".
struct MossTask {
  std::string text;
  bool done = false;
};

namespace MossTaskStore {
constexpr const char* DIR = "/moss";
constexpr const char* PATH = "/moss/tasks.txt";
constexpr size_t MAX_TASKS = 64;
constexpr size_t MAX_TEXT = 120;

// Replaces `tasks` with the file contents. A missing file gives an empty list.
void load(std::vector<MossTask>& tasks);
bool save(const std::vector<MossTask>& tasks);
}  // namespace MossTaskStore
