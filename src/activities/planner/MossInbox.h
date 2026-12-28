#pragma once

#include <string>
#include <vector>

// Brain dump inbox: thoughts waiting to be sorted, one per line in
// /moss/inbox.txt, oldest first. Plain text, so it can be edited anywhere.
namespace MossInbox {
constexpr const char* PATH = "/moss/inbox.txt";
constexpr size_t MAX_ITEMS = 200;
constexpr size_t MAX_TEXT = 200;

void load(std::vector<std::string>& items);
bool save(const std::vector<std::string>& items);
// Adds one thought at the end. False when the inbox is full or the card fails.
bool append(std::string text);
}  // namespace MossInbox
