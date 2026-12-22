#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

// Cursor and sentence helpers for the Moss writer. Pure functions on UTF-8
// text, so they can be tested on a computer. No allocation.
namespace MossText {

inline bool isContinuation(const char c) { return (static_cast<uint8_t>(c) & 0xC0) == 0x80; }

inline size_t nextChar(const std::string_view s, size_t i) {
  if (i >= s.size()) return s.size();
  ++i;
  while (i < s.size() && isContinuation(s[i])) ++i;
  return i;
}

inline size_t prevChar(const std::string_view s, size_t i) {
  if (i == 0) return 0;
  --i;
  while (i > 0 && isContinuation(s[i])) --i;
  return i;
}

inline bool endsSentence(const char c) { return c == '.' || c == '!' || c == '?'; }

struct Range {
  size_t start;
  size_t end;  // exclusive
};

// The sentence the cursor is in. A sentence ends after . ! or ? and at a line
// break. A finished sentence stays current until the first letter of the next
// one is typed, so it turns gray only when you move on.
inline Range sentenceAt(const std::string_view s, const size_t cursor) {
  size_t start = cursor;
  while (start > 0 && !endsSentence(s[start - 1]) && s[start - 1] != '\n') --start;
  size_t first = start;  // first non-space character of this sentence
  while (first < cursor && s[first] == ' ') ++first;
  if (first == cursor && start > 0) {
    // Nothing typed yet after the boundary: the previous sentence is current.
    size_t end = start;
    if (s[end - 1] == '\n') --end;  // a line break is not part of the sentence
    size_t prev = end;
    while (prev > 0 && endsSentence(s[prev - 1])) --prev;  // "..." and "?!"
    while (prev > 0 && !endsSentence(s[prev - 1]) && s[prev - 1] != '\n') --prev;
    while (prev < end && s[prev] == ' ') ++prev;
    return {prev, end};
  }
  size_t end = cursor;
  while (end < s.size() && s[end] != '\n') {
    if (endsSentence(s[end++])) {
      // Keep "..." and "?!" together with their sentence.
      while (end < s.size() && endsSentence(s[end])) ++end;
      break;
    }
  }
  return {first, end};
}

}  // namespace MossText
