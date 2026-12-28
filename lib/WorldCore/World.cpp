#include "World.h"

#include <algorithm>
#include <cstdlib>

namespace world {

namespace {
struct KindInfo {
  const char* folder;
  const char* one;
};
constexpr KindInfo KINDS[KIND_COUNT] = {{"Places", "place"},       {"People", "person"}, {"Factions", "faction"},
                                        {"Creatures", "creature"}, {"Items", "item"},    {"Lore", "lore"},
                                        {"Events", "event"}};

constexpr int QUESTIONS_PER_KIND = 8;
constexpr const char* QUESTIONS[KIND_COUNT][QUESTIONS_PER_KIND] = {
    {"What does it smell like at dawn?", "Who is not allowed in, and why?", "What was here before?",
     "What do people come here to buy, steal or forget?", "What sound tells you that you are close?",
     "What is everyone here pretending not to notice?", "What happens here only once a year?",
     "Which part of it is falling apart?"},
    {"What do they want that they would never admit?", "Who are they lying to?", "What do they carry everywhere?",
     "What did they lose, and who has it now?", "What rule do they always break?", "Who would miss them first?",
     "What are they good at that no one asks about?", "What would make them leave home tonight?"},
    {"What do they say they want, and what do they really want?", "How do you join, and how do you leave?",
     "Who pays for all this?", "What sign do members use to know each other?", "Which old promise did they break?",
     "Who is about to split from them?", "What do they do that is truly kind?", "What are they hiding in the cellar?"},
    {"What does it eat, and what eats it?", "What do children say about it?", "Where does it sleep?",
     "What do people use its bones, fur or song for?", "How do you know one has been here?", "What is it afraid of?",
     "What does it do when the seasons change?", "Has anyone ever tamed one?"},
    {"Who made it, and who paid the price?", "What does it cost to use?", "Who is looking for it right now?",
     "How does it break?", "What do people wrongly believe about it?", "Where was it hidden the longest?",
     "What does it look like in the dark?", "What was it before it was this?"},
    {"Who tells this story, and who tells it differently?", "Which part of it is a lie?",
     "What do people do every day because of it?", "Who is punished for doubting it?",
     "What does it say happens when you die?", "What word does no one say out loud?", "How is it taught to children?",
     "What would prove it wrong?"},
    {"Who won, and who says they won?", "What small thing started it?", "What was never found afterwards?",
     "How is it remembered today?", "Who was somewhere else that day, and why?", "What could have stopped it?",
     "What did it make possible?", "What ended on the same day?"}};

// Asked as well as the ones above.
constexpr int GENRE_QUESTIONS = 3;
constexpr const char* MORE_QUESTIONS[GENRE_COUNT][KIND_COUNT][GENRE_QUESTIONS] = {
    {{"Which god or ghost is owed a gift here?", "What is buried under it?", "Which road here is no longer used?"},
     {"What oath binds them?", "What omen were they born under?", "Which old tale do they think is about them?"},
     {"What relic do they guard?", "Which crown do they not bow to?", "What do they swear on?"},
     {"Which saint or spell keeps it away?", "What is it called in the old tongue?", "What did it guard, long ago?"},
     {"Whose name is worked into it?", "What does it do on a night with no moon?", "What does it want?"},
     {"Which part is only sung?", "Who may not hear it?", "What bargain does it hide?"},
     {"What sign came the night before?", "Which house ended there?", "What grows there now?"}},
    {{"What keeps the air, light or water on?", "Who watches the cameras here?", "What do the lower levels call it?"},
     {"What was replaced in them, and does it still hurt?", "What does their record say that is wrong?",
      "Who holds their debt?"},
     {"What do they do with what they know about people?", "Which machine do they depend on?",
      "Which planet or street do they not control?"},
     {"Was it found, grown or built?", "What does it hear that we cannot?", "What happens to a crew that finds one?"},
     {"Who can switch it off?", "What does it record?", "What does it do when no one is using it?"},
     {"Which file about it is locked?", "Who gains if people keep believing it?", "What did the first signal say?"},
     {"What did the log leave out?", "Who had left the day before?", "What still does not work since then?"}}};

constexpr const char* STARTS[] = {"Al", "Bre", "Cor", "Da",  "Es",   "Fen", "Gal",  "Hal", "Is",   "Jor",
                                  "Ka", "Lum", "Mor", "Ny",  "Or",   "Per", "Quil", "Ros", "Sel",  "Tam",
                                  "Ul", "Ver", "Wyn", "Yar", "Zeph", "Ash", "Oth",  "Ily", "Thal", "Riv"};
constexpr const char* MIDDLES[] = {"a", "e", "i", "o", "ar", "en", "il", "or", "un", "ei", "ath", "ess"};
constexpr const char* PERSON_ENDS[] = {"na", "ric", "th", "la", "ven", "mir", "s", "dra", "lo", "wen", "k", "sa"};
constexpr const char* PLACE_ENDS[] = {"ford", "mere", "hold", "wick", "haven", "moor", "fell", "gate", "reach", "dal"};
constexpr const char* BEAST_ENDS[] = {"wing", "maw", "hound", "stag", "moth", "eel", "crow", "back", "claw", "hare"};
constexpr const char* ADJECTIVES[] = {"Hollow", "Silver", "Last",   "Quiet",  "Burning", "Salt",
                                      "Broken", "Ninth",  "Gilded", "Sunken", "Red",     "Patient"};
constexpr const char* FACTION_NOUNS[] = {"Hand", "Choir", "Ledger", "Lantern", "Oath", "Court", "Needle", "Tide"};
constexpr const char* ITEM_NOUNS[] = {"Key", "Bell", "Mirror", "Knife", "Compass", "Crown", "Thread", "Lamp"};
constexpr const char* LORE_NOUNS[] = {"Law", "Hymn", "Bargain", "Prophecy", "Calendar", "Curse", "Tongue", "Rite"};
constexpr const char* EVENT_NOUNS[] = {"War", "Frost", "Wedding", "Flood", "Truce", "Eclipse", "Fire", "Return"};

constexpr const char* SF_PERSON_FIRST[] = {"Ada",  "Bex", "Cato", "Dex",  "Ines",  "Juno", "Kai",  "Lio",
                                           "Mara", "Nox", "Oren", "Pax",  "Rho",   "Sol",  "Tae",  "Vika",
                                           "Wren", "Xan", "Yuki", "Zane", "Imani", "Teo",  "Noor", "Ravi"};
constexpr const char* SF_PERSON_LAST[] = {"Voss",  "Okoro", "Lin",  "Marsh", "Tanaka", "Reyes", "Kade",  "Sorin",
                                          "Halse", "Quill", "Osei", "Drax",  "Ibarra", "Novak", "Sable", "Flint"};
constexpr const char* SF_PLACES[] = {"Station", "Prime", "Deep",   "Yard",  "Heights",
                                     "Ring",    "Gate",  "Colony", "Array", "Dock"};
constexpr const char* SF_ADJECTIVES[] = {"Silent", "Neon",  "Zero",  "Second",   "Orbital", "Glass",
                                         "Broken", "Ninth", "Black", "Borrowed", "Iron",    "Last"};
constexpr const char* SF_BEAST_ENDS[] = {"drone", "crawler", "mite", "swarm", "jelly", "worm", "shell", "runner"};
constexpr const char* SF_FACTION_NOUNS[] = {"Syndicate",  "Union",  "Fleet",  "Protocol",
                                            "Collective", "Bureau", "Signal", "Crew"};
constexpr const char* SF_ITEM_NOUNS[] = {"Core", "Chip", "Drive", "Beacon", "Suit", "Key", "Lens", "Reactor"};
constexpr const char* SF_LORE_NOUNS[] = {"Directive", "Signal",   "Theorem",  "Accord",
                                         "Broadcast", "Equation", "Protocol", "Archive"};
constexpr const char* SF_EVENT_NOUNS[] = {"Blackout", "Launch", "Strike",     "Breach",
                                          "Contact",  "Merger", "Evacuation", "Crash"};

template <size_t N>
const char* pick(const char* const (&list)[N], Random& rng) {
  return list[rng.below(static_cast<int>(N))];
}

char lower(const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

// Start of the next [[link]] at or after `from`. Links do not cross lines.
bool nextLink(const std::string_view text, const size_t from, size_t& nameStart, size_t& nameEnd, size_t& after) {
  size_t open = text.find("[[", from);
  while (open != std::string_view::npos) {
    const size_t start = open + 2;
    const size_t close = text.find("]]", start);
    if (close == std::string_view::npos) return false;
    const std::string_view inner = text.substr(start, close - start);
    const size_t again = inner.rfind("[[");
    if (inner.find('\n') == std::string_view::npos && again == std::string_view::npos && !inner.empty()) {
      nameStart = start;
      nameEnd = start + std::min(inner.find('|'), inner.size());
      after = close + 2;
      return true;
    }
    open = text.find("[[", start);
  }
  return false;
}

std::string_view trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
  return s;
}
}  // namespace

const char* folderOf(const Kind kind) { return KINDS[static_cast<int>(kind)].folder; }
const char* singular(const Kind kind) { return KINDS[static_cast<int>(kind)].one; }

uint32_t Random::next() {
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}

std::string safeName(const std::string_view raw) {
  static constexpr std::string_view BAD = "/\\:*?\"<>|#^[]";
  std::string out;
  out.reserve(std::min(raw.size(), MAX_NAME));
  for (const char c : raw) {
    const bool blank = static_cast<uint8_t>(c) <= ' ' || c == 0x7F || BAD.find(c) != std::string_view::npos;
    if (!blank) {
      out.push_back(c);
    } else if (!out.empty() && out.back() != ' ') {
      out.push_back(' ');
    }
  }
  if (out.size() > MAX_NAME) {
    size_t end = MAX_NAME;
    while (end > 0 && (static_cast<uint8_t>(out[end]) & 0xC0) == 0x80) --end;  // keep UTF-8 whole
    out.resize(end);
  }
  // FAT drops trailing dots and spaces; a leading dot would hide the file.
  while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
  size_t lead = 0;
  while (lead < out.size() && (out[lead] == '.' || out[lead] == ' ')) ++lead;
  return out.substr(lead);
}

bool sameName(const std::string_view a, const std::string_view b) {
  return a.size() == b.size() &&
         std::equal(a.begin(), a.end(), b.begin(), [](const char x, const char y) { return lower(x) == lower(y); });
}

bool nameLess(const std::string_view a, const std::string_view b) {
  return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(),
                                      [](const char x, const char y) { return lower(x) < lower(y); });
}

std::vector<std::string> linksIn(const std::string_view text) {
  std::vector<std::string> out;
  size_t start = 0;
  size_t end = 0;
  size_t pos = 0;
  while (nextLink(text, pos, start, end, pos)) {
    const std::string_view name = trim(text.substr(start, end - start));
    if (name.empty()) continue;
    if (std::none_of(out.begin(), out.end(), [&](const std::string& s) { return sameName(s, name); })) {
      out.emplace_back(name);
    }
  }
  return out;
}

bool linksTo(const std::string_view text, const std::string_view name) {
  size_t start = 0;
  size_t end = 0;
  size_t pos = 0;
  while (nextLink(text, pos, start, end, pos)) {
    if (sameName(trim(text.substr(start, end - start)), name)) return true;
  }
  return false;
}

bool renameLinks(std::string& text, const std::string_view from, const std::string_view to) {
  std::string out;
  size_t copied = 0;
  size_t start = 0;
  size_t end = 0;
  size_t pos = 0;
  while (nextLink(text, pos, start, end, pos)) {
    if (!sameName(trim(std::string_view(text).substr(start, end - start)), from)) continue;
    out.append(text, copied, start - copied);
    out.append(to);
    copied = end;
  }
  if (copied == 0) return false;
  out.append(text, copied, std::string::npos);
  text = std::move(out);
  return true;
}

bool eventYear(const std::string_view text, int& year) {
  size_t pos = 0;
  while (pos < text.size()) {
    const size_t end = std::min(text.find('\n', pos), text.size());
    const std::string_view line = trim(text.substr(pos, end - pos));
    pos = end + 1;
    if (line.size() < 6 || !sameName(line.substr(0, 5), "When:")) continue;
    const std::string value(trim(line.substr(5)));
    char* stop = nullptr;
    const long parsed = strtol(value.c_str(), &stop, 10);
    if (stop == value.c_str()) return false;
    year = static_cast<int>(std::clamp(parsed, -999999L, 999999L));
    return true;
  }
  return false;
}

const char* genreName(const Genre genre) { return genre == Genre::SciFi ? "Science fiction" : "Fantasy"; }

const char* question(const Kind kind, const Genre genre, Random& rng) {
  const int n = rng.below(QUESTIONS_PER_KIND + GENRE_QUESTIONS);
  const int k = static_cast<int>(kind);
  return n < QUESTIONS_PER_KIND ? QUESTIONS[k][n] : MORE_QUESTIONS[static_cast<int>(genre)][k][n - QUESTIONS_PER_KIND];
}

namespace {
std::string sciFiName(const Kind kind, Random& rng) {
  auto titled = [&](const char* noun) { return std::string("The ") + pick(SF_ADJECTIVES, rng) + " " + noun; };
  switch (kind) {
    case Kind::Place: {
      const std::string root = std::string(pick(STARTS, rng)) + pick(MIDDLES, rng);
      if (rng.below(4) == 0) return "Sector " + std::to_string(2 + rng.below(97));
      return root + " " + pick(SF_PLACES, rng);
    }
    case Kind::Person: {
      const std::string first = pick(SF_PERSON_FIRST, rng);
      return first + " " + pick(SF_PERSON_LAST, rng);
    }
    case Kind::Creature: {
      const std::string first = pick(SF_ADJECTIVES, rng);
      return first + " " + pick(SF_BEAST_ENDS, rng);
    }
    case Kind::Faction:
      return titled(pick(SF_FACTION_NOUNS, rng));
    case Kind::Item:
      return titled(pick(SF_ITEM_NOUNS, rng));
    case Kind::Lore:
      return titled(pick(SF_LORE_NOUNS, rng));
    case Kind::Event:
      return titled(pick(SF_EVENT_NOUNS, rng));
  }
  return {};
}
}  // namespace

std::string makeName(const Kind kind, const Genre genre, Random& rng) {
  if (genre == Genre::SciFi) return sciFiName(kind, rng);
  std::string root = pick(STARTS, rng);
  const char last = root.back();
  const bool vowel = last == 'a' || last == 'e' || last == 'i' || last == 'o' || last == 'u' || last == 'y';
  auto titled = [&](const char* noun) { return std::string("The ") + pick(ADJECTIVES, rng) + " " + noun; };
  switch (kind) {
    case Kind::Place:
      return root + (vowel ? "l" : pick(MIDDLES, rng)) + pick(PLACE_ENDS, rng);
    case Kind::Person:
      return root + (vowel ? "" : pick(MIDDLES, rng)) + pick(PERSON_ENDS, rng);
    case Kind::Creature:
      return std::string(pick(ADJECTIVES, rng)) + pick(BEAST_ENDS, rng);
    case Kind::Faction:
      return titled(pick(FACTION_NOUNS, rng));
    case Kind::Item:
      return titled(pick(ITEM_NOUNS, rng));
    case Kind::Lore:
      return titled(pick(LORE_NOUNS, rng));
    case Kind::Event:
      return titled(pick(EVENT_NOUNS, rng));
  }
  return root;
}

}  // namespace world
