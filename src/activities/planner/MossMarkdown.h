#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

// The small part of Markdown the Moss writer shows: headings, lists, quotes,
// **bold** and *italic*. The marks stay on the page, as in iA Writer; they
// only change how the text around them is drawn. No allocation.
namespace MossMarkdown {

enum class Block : uint8_t { Text, Heading1, Heading2, List, Quote };

// Inline state bits; they match EpdFontFamily::BOLD and ITALIC.
constexpr uint8_t BOLD = 1;
constexpr uint8_t ITALIC = 2;

// The kind of a paragraph, from the marker at its start.
inline Block blockOf(const std::string_view para) {
  if (para.size() >= 2 && para[0] == '#') {
    size_t hashes = 0;
    while (hashes < para.size() && para[hashes] == '#') ++hashes;
    if (hashes <= 6 && hashes < para.size() && para[hashes] == ' ') {
      return hashes == 1 ? Block::Heading1 : Block::Heading2;
    }
  }
  if (para.size() >= 2 && (para[0] == '-' || para[0] == '*' || para[0] == '+') && para[1] == ' ') {
    return Block::List;
  }
  if (para.size() >= 2 && para[0] == '>' && para[1] == ' ') return Block::Quote;
  size_t digits = 0;
  while (digits < para.size() && digits < 3 && para[digits] >= '0' && para[digits] <= '9') ++digits;
  if (digits > 0 && digits + 1 < para.size() && para[digits] == '.' && para[digits + 1] == ' ') {
    return Block::List;
  }
  return Block::Text;
}

inline bool isMark(const char c) { return c == '*' || c == '_'; }

// Style of one space-separated word, given the inline state before it.
// Leading marks switch styles on before the word, trailing marks switch them
// off after it, so "**bold words**" spans words. Updates `state`.
inline uint8_t wordStyle(const std::string_view word, uint8_t& state) {
  size_t marks = 0;
  while (marks < word.size() && isMark(word[marks])) ++marks;
  if (marks == word.size()) return state;  // a lone "*" or "---" is just text

  size_t i = 0;
  while (i < word.size() && isMark(word[i])) {
    if (i + 1 < word.size() && word[i + 1] == word[i]) {
      state ^= BOLD;
      i += 2;
    } else {
      state ^= ITALIC;
      i += 1;
    }
  }
  const uint8_t style = state;
  size_t end = word.size();
  while (end > i && isMark(word[end - 1])) {
    if (end >= i + 2 && word[end - 2] == word[end - 1]) {
      state ^= BOLD;
      end -= 2;
    } else {
      state ^= ITALIC;
      end -= 1;
    }
  }
  return style;
}

}  // namespace MossMarkdown
