// Player-facing text (issue #85, include/Text.h): every key the code names
// is in assets/text/en.txt with the placeholders the code fills, en.txt has
// no key nothing uses, and any other locale file only translates en's keys.
#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "ArenaData.h"
#include "HeroTutorial.h"
#include "Prompts.h"
#include "Text.h"

#ifndef GAMBIT_SOURCE_DIR
#define GAMBIT_SOURCE_DIR "."
#endif

namespace {

std::set<std::string> split(const std::string& list) {
  std::set<std::string> out;
  std::stringstream in(list);
  std::string item;
  while (std::getline(in, item, ',')) {
    if (!item.empty()) out.insert(item);
  }
  return out;
}

std::set<std::string> placeholderSet(const std::string& text) {
  auto names = Text::placeholders(text);
  return {names.begin(), names.end()};
}

std::string readFile(const std::filesystem::path& path) {
  std::ifstream file(path);
  assert(file.is_open());
  std::stringstream buffer;
  buffer << file.rdbuf();
  return buffer.str();
}

void test_ParseFormat() {
  std::vector<std::pair<std::string, std::string>> out;
  std::string error;
  bool ok = Text::parse(
      "# comment\n"
      "\n"
      "a.b = Hello {name}\n"
      "a.quoted = \"  padded \"\n"
      "a.escapes = one\\ntwo \\\"q\\\"\n",
      out, error);
  assert(ok);
  assert(out.size() == 3);
  assert(out[0].first == "a.b" && out[0].second == "Hello {name}");
  assert(out[1].second == "  padded ");
  assert(out[2].second == "one\ntwo \"q\"");

  out.clear();
  assert(!Text::parse("a = 1\na = 2\n", out, error));
  assert(error.find("repeats") != std::string::npos);
  out.clear();
  assert(!Text::parse("Bad Key = x\n", out, error));
  out.clear();
  assert(!Text::parse("a = {Bad}\n", out, error));
  out.clear();
  assert(!Text::parse("no equals sign\n", out, error));

  auto names = Text::placeholders("{a} and {b} and {a}");
  assert((names == std::vector<std::string>{"a", "b", "a"}));
  assert(Text::num(4.25, 1) == "4.2" || Text::num(4.25, 1) == "4.3");
  assert(Text::num(12.0, 0) == "12");
  std::cout << "  parse and format helpers: ok\n";
}

void test_FmtFillsValues() {
  // A real key: the ship distance line on the HUD.
  std::string line =
      Text::fmt(Text::Id::HudShipDistance, {{"ship", Text::num(42.4f, 0)}});
  assert(line == "Ship 42m");
  // Ints, floats and strings.
  assert(Text::fmt(Text::Id::LobbyPicked, {{"picked", 2}, {"total", 4}}) ==
         "2 of 4 players have picked a character");
  std::cout << "  fmt fills named values: ok\n";
}

// Every Id is in en.txt with exactly the placeholders it declares.
void test_CodeKeysExist() {
  for (int i = 0; i < static_cast<int>(Text::Id::Count); i++) {
    auto id = static_cast<Text::Id>(i);
    const char* key = Text::keyOf(id);
    if (!Text::has(key)) {
      std::cerr << "missing from en.txt: " << key << "\n";
      assert(false);
    }
  }
  std::cout << "  every Text::Id has an en.txt line: ok\n";
}

// en.txt (and every other locale file) against the code: no unused keys,
// and each key's {placeholders} are the ones the code fills.
void test_LocaleFiles() {
  // What the code uses, and the placeholders it fills for each key.
  std::map<std::string, std::set<std::string>> used;
  for (int i = 0; i < static_cast<int>(Text::Id::Count); i++) {
    auto id = static_cast<Text::Id>(i);
    assert(used.count(Text::keyOf(id)) == 0 && "two Ids share a key");
    used[Text::keyOf(id)] = split(Text::argsOf(id));
  }
  std::set<std::string> tableKeys;
  for (const std::string& key : Arena::textKeys()) tableKeys.insert(key);
  {
    // The one-time prompts' wording (assets/prompts.csv names the keys).
    Prompts::Table prompts;
    std::string perror;
    assert(Prompts::loadFile(
        (std::filesystem::path(GAMBIT_SOURCE_DIR) / "assets" / "prompts.csv")
            .string(),
        prompts, perror));
    for (const std::string& key : Prompts::textKeys(prompts)) {
      tableKeys.insert(key);
    }
  }
  for (const std::string& key : HeroTutorial::textKeys()) tableKeys.insert(key);

  std::filesystem::path dir =
      std::filesystem::path(GAMBIT_SOURCE_DIR) / "assets" / "text";
  std::vector<std::pair<std::string, std::string>> en;
  std::string error;
  assert(Text::parse(readFile(dir / "en.txt"), en, error));
  std::map<std::string, std::string> enText(en.begin(), en.end());

  for (const auto& [key, args] : used) {
    assert(enText.count(key));
    if (placeholderSet(enText[key]) != args) {
      std::cerr << key << ": en.txt placeholders differ from the code's\n";
      assert(false);
    }
  }
  for (const std::string& key : tableKeys) {
    if (!enText.count(key)) {
      std::cerr << "table key missing from en.txt: " << key << "\n";
      assert(false);
    }
  }
  int unused = 0;
  for (const auto& [key, text] : en) {
    if (!used.count(key) && !tableKeys.count(key)) {
      std::cerr << "unused key in en.txt: " << key << "\n";
      unused++;
    }
  }
  assert(unused == 0);

  // Other locales: a subset of en's keys, same placeholders per key.
  int locales = 0;
  for (const auto& entry : std::filesystem::directory_iterator(dir)) {
    if (entry.path().extension() != ".txt" || entry.path().stem() == "en") {
      continue;
    }
    locales++;
    std::vector<std::pair<std::string, std::string>> other;
    assert(Text::parse(readFile(entry.path()), other, error));
    for (const auto& [key, text] : other) {
      if (!enText.count(key)) {
        std::cerr << entry.path() << ": unknown key " << key << "\n";
        assert(false);
      }
      if (placeholderSet(text) != placeholderSet(enText[key])) {
        std::cerr << entry.path() << ": " << key
                  << " has other placeholders than en\n";
        assert(false);
      }
    }
  }
  std::cout << "  en.txt: " << en.size() << " keys, none unused; "
            << locales << " other locale(s) checked: ok\n";
}

// Building every table's text runs every fmt with the rules' numbers: a
// placeholder without a value (or the reverse) asserts here.
void test_TablesResolve() {
  for (uint32_t id = 0; id <= 32; id++) {
    const Arena::KitInfo* kit = Arena::kitInfo(id);
    if (kit) {
      // (Lilith has no title yet: an empty string, not a key.)
      assert(kit->title != nullptr);
      assert(kit->passiveDescription && *kit->passiveDescription);
    }
    for (int p = 0; p < Arena::PART_COUNT; p++) {
      std::string text =
          Arena::partDescription(static_cast<Arena::InfusionPart>(p), id);
      assert(!text.empty() && text.find('{') == std::string::npos);
    }
  }
  for (int i = 0; i < Arena::suitNodeCount(); i++) {
    const std::string desc = Arena::suitNode(i).description;
    assert(!desc.empty() && desc.find('{') == std::string::npos);
  }
  for (int g = 1; g <= Arena::GENUS_COUNT; g++) {
    for (int grade = Arena::GRADE_RAW; grade <= Arena::GRADE_EXALTED; grade++) {
      std::string text = Arena::crownText(static_cast<Arena::Genus>(g), grade);
      assert(text.find('{') == std::string::npos);
    }
  }
  for (int k = 0; k < static_cast<int>(Arena::EnemyKind::Count); k++) {
    assert(*Arena::enemyName(static_cast<Arena::EnemyKind>(k)) != '\0');
  }
  // The talent text follows its tuning: Plating says 8% today.
  const std::string plating =
      Arena::suitNode(static_cast<int>(Arena::Talent::Plating)).description;
  assert(plating == "Take 8% less damage.");
  std::cout << "  kit, talent, part and Crown text resolves: ok\n";
}

}  // namespace

int main() {
  std::cout << "Text tests\n";
  test_ParseFormat();
  test_FmtFillsValues();
  test_CodeKeysExist();
  test_LocaleFiles();
  test_TablesResolve();
  std::cout << "All text tests passed\n";
  return 0;
}
