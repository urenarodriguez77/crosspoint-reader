#pragma once

#include <string>

// Focus blocks, one line each in /moss/focus-log.csv:
//   when,minutes,planned,finished,task
// XP is worked out from this file, so editing it in Drive changes XP too.
namespace MossFocusLog {

constexpr const char* PATH = "/moss/focus-log.csv";
constexpr int FINISH_BONUS = 5;  // extra XP for staying to the end of a block
constexpr int MIN_MINUTES = 1;
constexpr int MAX_MINUTES = 180;

struct Stats {
  int blocks = 0;
  int minutes = 0;
  int xp = 0;
  int level = 1;
  int xpInLevel = 0;    // XP earned towards the next level
  int xpForLevel = 60;  // XP the current level needs
};

// 1 XP per focused minute, plus the bonus for a finished block.
inline int xpFor(const int minutes, const bool finished) { return minutes + (finished ? FINISH_BONUS : 0); }

// Level 1 needs 60 XP, and each level after needs 30 more than the last.
inline void applyLevel(Stats& s) {
  s.level = 1;
  s.xpForLevel = 60;
  s.xpInLevel = s.xp;
  while (s.xpInLevel >= s.xpForLevel) {
    s.xpInLevel -= s.xpForLevel;
    ++s.level;
    s.xpForLevel = 60 + 30 * (s.level - 1);
  }
}

bool append(int minutes, int planned, bool finished, const std::string& task);
Stats load();

}  // namespace MossFocusLog
