#pragma once

// The player's own progress, in one versioned save (docs: Player save card).
//
// One small JSON file per player (per couch slot), the same code on desktop
// and in the browser build; only where the file lives differs:
//
//   desktop  SDL_GetPrefPath("Gambit", "AlienArena") + "profile.json"
//            (per-user app-data folder, never the install folder)
//   browser  /persist/profile.json on an IDBFS mount that is synced to the
//            browser's IndexedDB after every write (web/idbfs_pre.js).
//            Clearing site data resets progress. UNTESTED here: see the PR.
//
//   {
//     "version": 1,
//     "tutorialCompleted": true,
//     "tutorialCompletedAt": 1766800000,
//     "promptsSeen": ["first_pull", "first_boss"],
//     "meterLayout": [ {"stat":"damage","segment":"current","collapsed":false,
//                       "locked":true,"docked":true,"x":0,"y":0,"w":220,"h":0}
//                       ]
//   }
//
// Player data is not a programming error. A missing, unreadable, damaged or
// too-new file is a fresh profile and never a crash; a damaged file is moved
// to profile.json.bad before it can be overwritten, and a file from a newer
// game is never overwritten at all.
//
// Settings (volume, controls, host) stay in settings.ini: they belong to the
// machine, this belongs to the player.

#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "MeterLayout.h"

namespace PlayerProfile {

constexpr int VERSION = 1;
constexpr size_t MAX_BYTES = 64 * 1024;
constexpr size_t MAX_PROMPT_IDS = 1000;

struct Profile {
  bool tutorialCompleted = false;
  int64_t tutorialCompletedAt = 0;  // unix seconds; 0 when not completed
  std::set<std::string> promptsSeen;
  // Empty: the default layout.
  std::vector<Meters::LayoutWindow> meterLayout;

  bool operator==(const Profile& o) const;
};

enum class LoadResult {
  Ok,
  Missing,  // no file: a fresh profile
  Corrupt,  // unreadable, not JSON, wrong shape: fresh (file kept as .bad)
  TooNew,   // written by a newer game: fresh in memory, file never overwritten
};

std::string toJson(const Profile& p);

// Parses file text. Anything wrong returns Corrupt/TooNew and leaves `out`
// a fresh profile. Meter windows are pulled back on screen (screenW x screenH).
LoadResult fromJson(const std::string& text, float screenW, float screenH,
                    Profile& out);

// Reads `path`; `out` is a fresh profile unless the result is Ok.
LoadResult loadFile(const std::string& path, float screenW, float screenH,
                    Profile& out);

// Temp file beside `path`, then rename over it: a crash never leaves half a
// file. In the browser build, then flushes the IDBFS mount to IndexedDB.
bool saveFile(const std::string& path, const Profile& p);

// Where this player's profile lives: GAMBIT_PROFILE_FILE if set, else the
// per-user app-data folder (browser: /persist). profile[_slotN].json.
std::string defaultPath(int couchSlot);

// The client's open profile: load once at startup, then mutate and save().
// An empty path keeps nothing on disk (test and demo runs).
class Store {
 public:
  // Loads `path` (see loadFile). `isNew` afterwards: no usable file, so the
  // caller may import the legacy files once.
  void open(const std::string& path, float screenW, float screenH);
  bool isNew() const { return result_ != LoadResult::Ok; }
  LoadResult loadResult() const { return result_; }
  const std::string& path() const { return path_; }

  Profile& get() { return profile_; }
  const Profile& get() const { return profile_; }

  // Writes if the profile changed since the last write (or open). False if
  // the write failed or was refused (path empty is not a failure).
  bool save();

  void markTutorialCompleted(int64_t nowUnix);
  // The Settings button and --reset-profile: the intro plays next launch.
  void clearTutorialCompleted();
  // --reset-profile: a fresh profile, written at once.
  void reset();

 private:
  std::string path_;
  Profile profile_;
  Profile written_;
  LoadResult result_ = LoadResult::Missing;
  bool refuseWrites_ = false;  // a newer game's file is on disk
};

// The one the client uses.
Store& store();

}  // namespace PlayerProfile
