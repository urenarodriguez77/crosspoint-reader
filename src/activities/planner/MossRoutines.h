#pragma once

#include <string>
#include <vector>

struct MossRoutine {
  std::string name;
  std::vector<std::string> steps;
};

// Routines live in /moss/routines.txt, easy to edit in Drive:
//   # Morning
//   Drink a glass of water
//   # Evening
//   ...
// Each check-off is a line "date<TAB>routine<TAB>step" in
// /moss/routine-log.txt, so a new day starts unchecked and the history stays
// for later (streaks, wins).
namespace MossRoutines {

constexpr const char* DIR = "/moss";
constexpr const char* PATH = "/moss/routines.txt";
constexpr const char* LOG_PATH = "/moss/routine-log.txt";
constexpr size_t MAX_ROUTINES = 12;
constexpr size_t MAX_STEPS = 30;
constexpr size_t MAX_TEXT = 80;
// Oldest check-offs drop out past this (about 40 days of 20 checks), which
// also keeps the log small enough to sync.
constexpr size_t MAX_LOG_LINES = 800;

// Starts with a sample Morning and Evening routine when the file is missing.
void load(std::vector<MossRoutine>& out);
bool save(const std::vector<MossRoutine>& routines);
// Cleans a name for the files: no tabs or newlines, trimmed, at most MAX_TEXT.
std::string clean(std::string text);

// Local date "YYYY-MM-DD", or "no-date" when the clock was never set.
std::string today();
// Check-offs on `day`, as keys made by key().
void loadChecks(const std::string& day, std::vector<std::string>& keys);
std::string key(const std::string& routine, const std::string& step);
bool setChecked(const std::string& day, const std::string& routine, const std::string& step, bool checked);
// Unchecks every step of `routine` on `day`.
bool clearRoutine(const std::string& day, const std::string& routine);

}  // namespace MossRoutines
