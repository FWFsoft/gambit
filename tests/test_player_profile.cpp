// The player's save (PlayerProfile.h): a round trip, a missing file, every
// way a file can be damaged, versions, and that tutorialCompleted survives a
// "restart" (a second Store opening the same file). Files go in a temporary
// folder. The browser half (IDBFS) is not exercised here.
#undef NDEBUG
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "Logger.h"
#include "PlayerProfile.h"

using namespace PlayerProfile;

namespace {

const float SW = 1280.0f, SH = 720.0f;

std::filesystem::path tempDir() {
  static std::filesystem::path dir = [] {
    auto d = std::filesystem::temp_directory_path() / "gambit_profile_test";
    std::filesystem::remove_all(d);
    std::filesystem::create_directories(d);
    return d;
  }();
  return dir;
}

std::string slurp(const std::filesystem::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

void spit(const std::filesystem::path& p, const std::string& text) {
  std::ofstream out(p, std::ios::trunc | std::ios::binary);
  out << text;
}

Profile sample() {
  Profile p;
  p.tutorialCompleted = true;
  p.tutorialCompletedAt = 1766800000;
  p.promptsSeen = {"first_pull", "first_boss"};
  Meters::LayoutWindow docked;  // defaults: damage, current, docked
  Meters::LayoutWindow loose;
  loose.stat = Meters::Stat::Healing;
  loose.segment = Meters::Segment::Overall;
  loose.docked = false;
  loose.locked = false;
  loose.collapsed = true;
  loose.x = 40;
  loose.y = 300;
  loose.w = 220;
  loose.h = 90;
  p.meterLayout = {docked, loose};
  return p;
}

void roundTrip() {
  const auto file = tempDir() / "profile.json";
  const Profile in = sample();
  assert(saveFile(file.string(), in));
  Profile out;
  assert(loadFile(file.string(), SW, SH, out) == LoadResult::Ok);
  assert(out == in);
  assert(out.tutorialCompleted && out.tutorialCompletedAt == 1766800000);
  assert(out.promptsSeen.count("first_boss") == 1);
  assert(out.meterLayout.size() == 2 && out.meterLayout[1].collapsed &&
         out.meterLayout[1].stat == Meters::Stat::Healing &&
         out.meterLayout[1].x == 40.0f);
  // No temp file left behind.
  assert(!std::filesystem::exists(file.string() + ".tmp"));
  // A fresh profile also round-trips.
  assert(saveFile(file.string(), Profile{}));
  assert(loadFile(file.string(), SW, SH, out) == LoadResult::Ok &&
         out == Profile{});
  std::cout << "  round trip: ok\n";
}

void missingFileIsAFreshProfile() {
  Profile out = sample();
  assert(loadFile((tempDir() / "nope.json").string(), SW, SH, out) ==
         LoadResult::Missing);
  assert(out == Profile{} && !out.tutorialCompleted);
  assert(loadFile("", SW, SH, out) == LoadResult::Missing);
  // A folder where the file should be: not a crash.
  assert(loadFile(tempDir().string(), SW, SH, out) != LoadResult::Ok);
  assert(out == Profile{});
  std::cout << "  missing: ok\n";
}

void corruptFilesAreAFreshProfile() {
  const char* bad[] = {
      "",
      "not json at all",
      "{",
      "{\"version\": 1",
      "[]",
      "{\"version\": 1}",  // fields missing
      "{\"version\": \"1\", \"tutorialCompleted\": true}",
      "{\"version\": 0, \"tutorialCompleted\": true, \"tutorialCompletedAt\": "
      "0, "
      "\"promptsSeen\": [], \"meterLayout\": []}",
      "{\"version\": 1.5, \"tutorialCompleted\": true, "
      "\"tutorialCompletedAt\": 0, "
      "\"promptsSeen\": [], \"meterLayout\": []}",
      "{\"version\": 1, \"tutorialCompleted\": 1, \"tutorialCompletedAt\": 0, "
      "\"promptsSeen\": [], \"meterLayout\": []}",
      "{\"version\": 1, \"tutorialCompleted\": true, \"tutorialCompletedAt\": "
      "0, "
      "\"promptsSeen\": [\"Not An Id\"], \"meterLayout\": []}",
      "{\"version\": 1, \"tutorialCompleted\": true, \"tutorialCompletedAt\": "
      "0, "
      "\"promptsSeen\": [], \"meterLayout\": [{\"stat\": \"bogus\"}]}",
      "{\"version\": 1, \"version\": 1, \"tutorialCompleted\": true, "
      "\"tutorialCompletedAt\": 0, \"promptsSeen\": [], \"meterLayout\": []}",
      "{\"version\": 1, \"tutorialCompleted\": true} trailing",
      "\x01\x02\xff\xfe binary junk",
  };
  for (const char* text : bad) {
    Profile out = sample();
    assert(fromJson(text, SW, SH, out) == LoadResult::Corrupt);
    assert(out == Profile{});  // none of it is trusted
  }
  // A truncated real file.
  const std::string good = toJson(sample());
  Profile out;
  assert(fromJson(good, SW, SH, out) == LoadResult::Ok);
  for (size_t cut :
       {size_t{1}, good.size() / 3, good.size() / 2, good.size() - 3}) {
    assert(fromJson(good.substr(0, cut), SW, SH, out) == LoadResult::Corrupt);
  }
  // Too big, and absurdly deep.
  assert(fromJson(std::string(MAX_BYTES + 1, ' '), SW, SH, out) ==
         LoadResult::Corrupt);
  assert(fromJson(std::string(200, '[') + std::string(200, ']'), SW, SH, out) ==
         LoadResult::Corrupt);
  std::cout << "  corrupt: ok\n";
}

void meterWindowsAreKeptOnScreen() {
  Profile out;
  const std::string text =
      "{\"version\": 1, \"tutorialCompleted\": false, \"tutorialCompletedAt\": "
      "0, "
      "\"promptsSeen\": [], \"meterLayout\": [{\"stat\": \"damage\", "
      "\"segment\": \"current\", \"collapsed\": false, \"locked\": false, "
      "\"docked\": false, \"x\": 99999, \"y\": 99999, \"w\": 300, \"h\": 90}]}";
  assert(fromJson(text, 640.0f, 360.0f, out) == LoadResult::Ok);
  assert(out.meterLayout.size() == 1);
  assert(out.meterLayout[0].x + out.meterLayout[0].w <= 640.0f);
  assert(out.meterLayout[0].y + Meters::LAYOUT_HEADER_H <= 360.0f);
  std::cout << "  meter windows on screen: ok\n";
}

void versions() {
  Profile out;
  const std::string head = "{\"version\": ";
  const std::string tail =
      ", \"tutorialCompleted\": true, \"tutorialCompletedAt\": 5, "
      "\"promptsSeen\": [], \"meterLayout\": []}";
  assert(fromJson(head + "1" + tail, SW, SH, out) == LoadResult::Ok &&
         out.tutorialCompleted);
  assert(fromJson(head + "2" + tail, SW, SH, out) == LoadResult::TooNew);
  assert(out == Profile{});
  // What we write names the version we are.
  assert(toJson(Profile{}).find("\"version\": " + std::to_string(VERSION)) !=
         std::string::npos);

  // A newer game's file is used as a fresh profile and never overwritten.
  const auto file = tempDir() / "newer.json";
  const std::string theirs = head + "9" + tail;
  spit(file, theirs);
  Store s;
  s.open(file.string(), SW, SH);
  assert(s.loadResult() == LoadResult::TooNew && s.isNew());
  assert(!s.get().tutorialCompleted);
  s.markTutorialCompleted(7);
  assert(!s.save());
  assert(slurp(file) == theirs);
  // Unless the player asks for a reset by name.
  s.reset();
  assert(slurp(file) != theirs);
  Store again;
  again.open(file.string(), SW, SH);
  assert(again.loadResult() == LoadResult::Ok &&
         !again.get().tutorialCompleted);
  std::cout << "  versions: ok\n";
}

void tutorialSurvivesARestart() {
  const auto file = tempDir() / "restart.json";
  std::filesystem::remove(file);
  {
    Store first;  // first launch: no file, a fresh player
    first.open(file.string(), SW, SH);
    assert(first.isNew() && !first.get().tutorialCompleted);
    first.markTutorialCompleted(1766800123);
    first.get().promptsSeen.insert("first_pull");
    first.get().meterLayout = sample().meterLayout;
    assert(first.save());
  }
  {
    Store second;  // the next launch
    second.open(file.string(), SW, SH);
    assert(!second.isNew());
    assert(second.get().tutorialCompleted);
    assert(second.get().tutorialCompletedAt == 1766800123);
    assert(second.get().promptsSeen.count("first_pull") == 1);
    assert(second.get().meterLayout.size() == 2);
    // The Settings button: only the tutorial flag goes.
    second.clearTutorialCompleted();
  }
  {
    Store third;
    third.open(file.string(), SW, SH);
    assert(!third.get().tutorialCompleted &&
           third.get().tutorialCompletedAt == 0);
    assert(third.get().promptsSeen.count("first_pull") == 1);
    assert(third.get().meterLayout.size() == 2);
    // --reset-profile: everything goes.
    third.reset();
  }
  Store fourth;
  fourth.open(file.string(), SW, SH);
  assert(fourth.get() == Profile{});
  std::cout << "  tutorial survives a restart, replay button, reset: ok\n";
}

void deletedOrCorruptedSaveBootsFresh() {
  const auto file = tempDir() / "boots.json";
  {
    Store s;
    s.open(file.string(), SW, SH);
    s.markTutorialCompleted(1);
  }
  std::filesystem::remove(file);
  {
    Store s;  // deleted
    s.open(file.string(), SW, SH);
    assert(s.loadResult() == LoadResult::Missing && !s.get().tutorialCompleted);
    s.markTutorialCompleted(2);
  }
  spit(file, "{\"version\": 1, \"tutorialCompleted\": tr");  // half-written
  Store s;                                                   // corrupted
  s.open(file.string(), SW, SH);
  assert(s.loadResult() == LoadResult::Corrupt && !s.get().tutorialCompleted);
  // The damaged file is kept for a human, and the next save replaces it.
  assert(std::filesystem::exists(file.string() + ".bad"));
  s.markTutorialCompleted(3);
  Store t;
  t.open(file.string(), SW, SH);
  assert(t.loadResult() == LoadResult::Ok && t.get().tutorialCompletedAt == 3);
  std::cout << "  deleted or corrupted save boots fresh: ok\n";
}

void writesOnlyWhenChangedAndFailsQuietly() {
  const auto file = tempDir() / "quiet.json";
  std::filesystem::remove(file);
  Store s;
  s.open(file.string(), SW, SH);
  assert(s.save() && !std::filesystem::exists(file));  // nothing changed
  s.get().promptsSeen.insert("a");
  assert(s.save() && std::filesystem::exists(file));

  // No path: nothing on disk, not a failure (test and demo runs).
  Store none;
  none.open("", SW, SH);
  none.markTutorialCompleted(1);
  assert(none.save() && none.get().tutorialCompleted);

  // A place that cannot be written: false, no crash.
  Store bad;
  bad.open("/proc/definitely/not/writable/profile.json", SW, SH);
  bad.get().promptsSeen.insert("x");
  assert(!bad.save());
  assert(!saveFile("", Profile{}));
  std::cout << "  writes only on change, fails quietly: ok\n";
}

void pathPerPlatformAndSlot() {
  setenv("GAMBIT_PROFILE_FILE", "/x/y.json", 1);
  assert(defaultPath(-1) == "/x/y.json" && defaultPath(1) == "/x/y.json");
  unsetenv("GAMBIT_PROFILE_FILE");
  const std::string one = defaultPath(-1);
  const std::string slot = defaultPath(1);
  assert(one.size() > 12 && one.substr(one.size() - 12) == "profile.json");
  assert(slot.find("profile_slot1.json") != std::string::npos);
  // The per-user app-data folder, never the working or install folder.
  assert(one.find("Gambit") != std::string::npos);
  std::cout << "  path (" << one << "): ok\n";
}

}  // namespace

int main() {
  Logger::init();
  roundTrip();
  missingFileIsAFreshProfile();
  corruptFilesAreAFreshProfile();
  meterWindowsAreKeptOnScreen();
  versions();
  tutorialSurvivesARestart();
  deletedOrCorruptedSaveBootsFresh();
  writesOnlyWhenChangedAndFailsQuietly();
  pathPerPlatformAndSlot();
  std::filesystem::remove_all(tempDir());
  std::cout << "PlayerProfile: all passed\n";
  return 0;
}
