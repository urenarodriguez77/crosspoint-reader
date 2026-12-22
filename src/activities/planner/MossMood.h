#pragma once

#include <string>
#include <vector>

// Energy and mood check-ins, one line each in /moss/mood-log.txt:
//   2026-12-20 14:05<TAB>energy<TAB>mood
// Levels are 1 (low) to 5 (high); 0 means not given.
namespace MossMood {

constexpr const char* PATH = "/moss/mood-log.txt";
constexpr int LEVELS = 5;
constexpr size_t MAX_LINES = 1000;  // about a year of three check-ins a day
constexpr int CHART_DAYS = 7;

struct Entry {
  std::string when;  // "YYYY-MM-DD HH:MM", or "no-date ..." when the clock was never set
  int energy = 0;
  int mood = 0;
};

struct Day {
  std::string date;   // "YYYY-MM-DD"
  char letter = ' ';  // weekday initial, for the chart
  float energy = 0;   // average, 0 when there was no check-in
  float mood = 0;
};

bool append(int energy, int mood);
// The newest `count` check-ins, newest first.
std::vector<Entry> recent(size_t count);
// The last CHART_DAYS days up to today, oldest first, with averages.
std::vector<Day> lastDays();

}  // namespace MossMood
