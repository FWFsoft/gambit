#pragma once

// The meter windows' layout, kept between launches (ArenaView::drawMeters).
// Now stored in the player profile (PlayerProfile.h); this file's text
// format survives only as the legacy import. Pure data here; the view owns
// when to read and write.
//
//   # Blue Zone meter layout
//   version 1
//   window stat=damage segment=current collapsed=0 locked=1 docked=1 w=220 h=0
//   window stat=hps segment=overall collapsed=0 locked=0 docked=0 x=40 y=300
//   w=220 h=90
//
// Stat and segment are written by name, never by number. Player data is not
// a programming error: a missing or damaged file is reported and the caller
// uses its default layout; nothing here asserts on what it reads.

#include <string>
#include <vector>

#include "MeterBook.h"

namespace Meters {

struct LayoutWindow {
  Stat stat = Stat::Damage;
  Segment segment = Segment::Current;
  bool collapsed = false;
  bool locked = true;
  bool docked = true;
  float x = 0.0f, y = 0.0f;  // only kept for a window that is not docked
  float w = 220.0f;
  float h = 0.0f;  // 0: as tall as its rows
};

constexpr int LAYOUT_VERSION = 1;
constexpr size_t LAYOUT_MAX_WINDOWS = 32;
constexpr size_t LAYOUT_MAX_BYTES = 16 * 1024;
// What the window code (ArenaHud.cpp) lets a window be.
constexpr float LAYOUT_MIN_W = 170.0f, LAYOUT_MAX_W = 600.0f;
constexpr float LAYOUT_MAX_H = 520.0f;
constexpr float LAYOUT_HEADER_H = 23.0f;

const char* statKey(Stat s);
const char* segmentKey(Segment s);
// The stat with this saved name; false for an unknown name.
bool statByKey(const std::string& key, Stat& out);

// Back into what the window code allows, and on screen. A docked window is
// always locked and has no place of its own. Used by the layout file and by
// the player profile (PlayerProfile.h) alike.
void clampWindow(LayoutWindow& w, float screenW, float screenH);

// The file's text for these windows (at most LAYOUT_MAX_WINDOWS).
std::string serializeLayout(const std::vector<LayoutWindow>& windows);

// Reads a layout. False, with `error` set, for anything wrong with it:
// garbage, truncation, an unknown stat or key, a number that is not finite
// or is out of range, no windows, too many, a newer version. `out` is left
// empty then. Positions are pulled back on screen (screenW x screenH is the
// game's own coordinate space).
bool parseLayout(const std::string& text, float screenW, float screenH,
                 std::vector<LayoutWindow>& out, std::string& error);

// false: no file, unreadable or too big (error set); else as parseLayout.
bool loadLayout(const std::string& path, float screenW, float screenH,
                std::vector<LayoutWindow>& out, std::string& error);

// Writes a temporary file beside `path`, then renames it over: a crash
// never leaves half a file.
bool saveLayout(const std::string& path,
                const std::vector<LayoutWindow>& windows);

// The OLD place (~/.gambit/meter_layout[_slotN]), kept only so the first
// launch after the player save can import it once. New saves go to the
// player profile (PlayerProfile.h), not here.
std::string layoutFilePath(int couchSlot);

}  // namespace Meters
