#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Moss planner tasks, kept on the SD card as plain text so they can also be
// edited from a computer: one task per line, "[ ] text" or "[x] text". A Top 3
// task ends with " #top1", " #top2" or " #top3".
struct MossTask {
  std::string text;
  bool done = false;
  uint8_t top = 0;  // 1..3 for a Top 3 slot, 0 otherwise
};

namespace MossTaskStore {
constexpr const char* DIR = "/moss";
constexpr const char* PATH = "/moss/tasks.txt";
constexpr size_t MAX_TASKS = 64;
constexpr size_t MAX_TEXT = 120;

// Replaces `tasks` with the file contents. A missing file gives an empty list.
void load(std::vector<MossTask>& tasks);
bool save(const std::vector<MossTask>& tasks);

constexpr uint8_t TOP_SLOTS = 3;
// Adds a task from outside the Today screen (the brain dump). With `toTop`
// it takes the next free Top 3 slot, or slot 3 when the Top 3 is full.
bool addTask(const std::string& text, bool toTop);

// Renumbers the Top 3 slots 1..n in their current order, so gaps close.
void compactTop(std::vector<MossTask>& tasks);
}  // namespace MossTaskStore
