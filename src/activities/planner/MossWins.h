#pragma once

#include <string>
#include <vector>

// Wins, one per line in /moss/wins.txt: "YYYY-MM-DD<TAB>text". Some are added
// for you (a task checked off, a focus block finished, a routine completed);
// you can add your own too.
namespace MossWins {

constexpr const char* PATH = "/moss/wins.txt";
constexpr size_t MAX_TEXT = 120;
constexpr size_t MAX_LINES = 1000;  // oldest wins drop out past this (keeps the file small enough to sync)

struct Win {
  std::string date;  // "YYYY-MM-DD", or "no-date"
  std::string text;
};

// Oldest first, as in the file.
void load(std::vector<Win>& out);
bool save(const std::vector<Win>& wins);
// Adds a win for today, unless the same text is already there today.
bool add(const std::string& text);
// Takes back today's win with this text (a task unchecked by mistake).
bool removeToday(const std::string& text);
// Local date `days` days before today ("YYYY-MM-DD"), or "" when the clock was never set.
std::string dateDaysAgo(int days);

}  // namespace MossWins
