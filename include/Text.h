#pragma once

// Player-facing text (issue #85). Every string a player reads lives in a
// keyed text file, assets/text/<locale>.txt, not in the code:
//
//   # a comment
//   hud.suit.title = SUIT INFUSIONS
//   hud.suit.empty = "  none yet"          (quotes keep edge spaces)
//   banner.diver.sub = Catch it: any stun ...
//   talent.plating.desc = Take {pct}% less damage.
//
// en.txt is always loaded; another locale is laid over it, so a
// translation can be dropped in later as a new file and a setting
// (Settings::language), with no code change. A key the translation lacks
// shows the English.
//
// Code names a string by Text::Id (include/TextKeys.def), so a typo in a
// key fails to compile. Data tables (kits, talents, infusions) name theirs
// by key string; tests/test_text.cpp checks that every key the code or the
// tables use is in en.txt, that en.txt has no unused keys, and that every
// placeholder is filled.
//
// Placeholders are named: "{damage}". Numbers come from the code's own
// tuning constants at the call site, so the text cannot drift from them.
// A missing key or placeholder asserts (Tiger Style); with asserts off the
// key itself (or "{name}") shows, so the gap is visible on screen.

#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

namespace Text {

enum class Id : uint16_t {
#define TEXT_KEY(id, key, args) id,
#include "TextKeys.def"
#undef TEXT_KEY
  Count
};

// The key ("hud.suit.title") and the declared placeholders ("scrap,cost",
// "" for none) of an Id.
const char* keyOf(Id id);
const char* argsOf(Id id);

// Loads en, then `locale` over it (when it is not "en"). Call before the
// first lookup to pick a language; otherwise the first lookup loads en.
// Returns false when en cannot be read.
bool setLocale(const std::string& locale);
const std::string& locale();

// A string with no placeholders. The reference stays valid for the run.
const std::string& get(Id id);
const char* cstr(Id id);
const std::string& get(const std::string& key);
// The text as written, {placeholders} and all, for a caller that fills its
// own (include/Prompts.h's {key:interact}).
const std::string& raw(const std::string& key);
const char* cstr(const std::string& key);

// One placeholder value. Floats print with %g unless pre-formatted with
// num().
struct Arg {
  const char* name;
  std::string value;
  Arg(const char* n, const std::string& v) : name(n), value(v) {}
  Arg(const char* n, const char* v) : name(n), value(v) {}
  Arg(const char* n, int v) : name(n), value(std::to_string(v)) {}
  Arg(const char* n, unsigned v) : name(n), value(std::to_string(v)) {}
  Arg(const char* n, long v) : name(n), value(std::to_string(v)) {}
  Arg(const char* n, double v);
  Arg(const char* n, float v) : Arg(n, static_cast<double>(v)) {}
};
// `v` with exactly `decimals` digits after the point ("12", "4.5").
std::string num(double v, int decimals);

// The string with every {name} filled. Every placeholder must have an arg
// and every arg a placeholder.
std::string fmt(Id id, std::initializer_list<Arg> args);
std::string fmt(const std::string& key, std::initializer_list<Arg> args);

// ---- For tests and tools --------------------------------------------------
bool has(const std::string& key);
std::vector<std::string> keys();  // every key en.txt defines, sorted
// The placeholder names in `text`, in order ("{a} and {b}" -> a, b).
std::vector<std::string> placeholders(const std::string& text);
// Parses `contents` (the file format above) into key/value pairs. Returns
// false and says why in `error` for a malformed line or a repeated key.
bool parse(const std::string& contents,
           std::vector<std::pair<std::string, std::string>>& out,
           std::string& error);

}  // namespace Text
