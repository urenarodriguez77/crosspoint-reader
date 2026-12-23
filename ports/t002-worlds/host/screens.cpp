// Draws the app's screens on a computer, from a made-up world, so a change can be
// seen without the device:  ports/t002-worlds/host/screens.sh <output folder>
#include <WorldStore.h>

#include <cstdio>
#include <filesystem>

#include "../../../test/world_core/DiskFiles.h"
#include "WorldApp.h"

namespace {
Canvas canvas;
std::string folder;
WorldApp* app;

void shot(const char* name) {
  app->draw(canvas);
  FILE* out = fopen((folder + "/" + name + ".pgm").c_str(), "wb");
  if (!out) return;
  fprintf(out, "P5 %d %d 255\n", Canvas::W, Canvas::H);
  for (int y = 0; y < Canvas::H; ++y) {
    for (int x = 0; x < Canvas::W; ++x) fputc(canvas.black(x, y) ? 0 : 255, out);
  }
  fclose(out);
}
void key(const Key k, const int times = 1) {
  for (int i = 0; i < times; ++i) app->press({k}, 0);
}
void ctrl(const char c) { app->press({Key::Char, c, true}, 0); }
void type(const std::string& text) {
  for (const char c : text) app->press({Key::Char, c}, 0);
}
}  // namespace

int main(const int argc, char** argv) {
  if (argc < 2) return 1;
  folder = argv[1];
  const std::string card = folder + "/card";
  std::filesystem::remove_all(card);
  std::filesystem::create_directories(card);
  DiskFiles files{card};

  world::Store store(files);
  std::string made;
  store.createWorld("The Saltmarch", made);
  store.createWorld("Glass Moons", made);
  const std::string w = "The Saltmarch";
  const auto page = [&](const world::Kind kind, const char* name, const char* text) {
    world::Entry entry;
    store.create(w, kind, name, nullptr, entry);
    store.writePage(w, entry, text);
  };
  using world::Kind;
  page(Kind::Place, "Harrow Quay",
       "The last port before the marsh. Tar, gulls and bad coffee.\n\nRun by the [[Tidewardens]], who charge a toll "
       "in salt. [[Ada Vance]] was born over the chandler's shop.");
  page(Kind::Place, "Fenmoor", "A village on stilts. Lamps are lit at noon.");
  page(Kind::Place, "The Drowned Bell", "It rings before every flood. See [[The Long Flood]].");
  page(Kind::Person, "Ada Vance",
       "A pilot who can read the tide by its smell.\n\n> What does she owe, and to whom?\n\nThe [[Tidewardens]] hold "
       "her mother's boat. She has never told anyone in [[Harrow Quay]].");
  page(Kind::Person, "Brother Osk", "Keeps [[The Drowned Bell]].");
  page(Kind::Faction, "Tidewardens", "They own the locks, so they own the water.");
  page(Kind::Creature, "Lantern eel", "Follows boats. Never the empty ones.");
  page(Kind::Event, "The Long Flood", "When: 312\n\nForty days of rain.");
  page(Kind::Event, "First salt toll", "When: 340\n");
  page(Kind::Event, "The locks are built", "When: 298\n");
  world::Map map;
  map.generate(5);
  map.setPin("Harrow Quay", 12, 8);
  map.setPin("Fenmoor", 22, 10);
  store.saveMap(w, map);

  WorldApp running(files, 7);
  app = &running;
  app->setBattery(82);
  app->setKeyboard("Corne");
  shot("1-worlds");
  key(Key::Down);
  key(Key::Enter);
  shot("2-world");
  key(Key::Down);
  key(Key::Enter);
  key(Key::Down);
  key(Key::Down);
  key(Key::Up);
  shot("3-places");
  type("q");
  shot("4-question");
  key(Key::Escape);
  key(Key::Escape);
  key(Key::Down);
  key(Key::Enter);
  key(Key::Enter);
  key(Key::End);
  type(" She would go back [[");
  shot("5-link");
  type("fen");
  key(Key::Enter);
  type(" if she could.");
  shot("6-page");
  key(Key::Escape);
  type("l");
  shot("7-links");
  key(Key::Escape);
  key(Key::Escape);
  key(Key::Down, 5);
  key(Key::Enter);
  shot("8-events");
  type("n");
  shot("9-name");
  key(Key::Escape);
  type("m");
  shot("10-map");
  key(Key::Down, 6);
  type("9");
  key(Key::Enter);
  key(Key::Left, 7);
  shot("11-paint");
  key(Key::Escape);
  key(Key::Escape);
  ctrl('x');
  key(Key::Menu);
  shot("12-menu");
  return 0;
}
