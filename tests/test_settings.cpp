// Audio settings (Settings): the slider curve, master x channel, mute, and
// a hand-edited settings file clamped into range. See docs/design/SFX.md.

#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>

#include "Settings.h"

namespace {

bool near(float a, float b) { return std::abs(a - b) < 1e-4f; }

void fullByDefault() {
  Settings s;
  assert(near(s.musicGain(), 1.0f));
  assert(near(s.sfxGain(), 1.0f));
}

void slidersFollowAPerceptualCurve() {
  // Half way sounds about half as loud: a quarter of the amplitude.
  assert(near(Settings::perceived(0.5f), 0.25f));
  assert(near(Settings::perceived(0.0f), 0.0f));
  assert(near(Settings::perceived(1.0f), 1.0f));
  assert(near(Settings::perceived(1.5f), 1.0f));  // clamped
}

void masterScalesBothChannels() {
  Settings s;
  s.masterVolume = 0.5f;
  s.musicVolume = 1.0f;
  s.sfxVolume = 0.5f;
  assert(near(s.musicGain(), 0.25f));
  assert(near(s.sfxGain(), 0.0625f));
  s.sfxVolume = 0.0f;
  assert(near(s.sfxGain(), 0.0f));
  assert(near(s.musicGain(), 0.25f));  // music unaffected
}

void muteSilencesEverything() {
  Settings s;
  s.muted = true;
  assert(s.musicGain() == 0.0f && s.sfxGain() == 0.0f);
}

void loadClampsAndRoundTrips() {
  const char* path = "test_settings_tmp.ini";
  {
    std::ofstream f(path);
    f << "masterVolume=3\nmusicVolume=-1\nsfxVolume=0.4\nmuted=false\n";
  }
  Settings s;
  assert(s.load(path));
  assert(s.masterVolume == 1.0f && s.musicVolume == 0.0f);
  assert(near(s.sfxVolume, 0.4f));
  s.muted = true;
  assert(s.save(path));
  Settings back;
  assert(back.load(path));
  assert(back.muted && near(back.sfxVolume, 0.4f));
  std::remove(path);
}

// The Direct host: empty when nothing is saved (or the key is missing from
// an older file), kept as typed, and back after a restart.
void hostAddressIsSavedAndMissingKeyIsEmpty() {
  assert(Settings{}.hostAddress.empty());

  const char* path = "test_settings_host_tmp.ini";
  {
    std::ofstream f(path);
    f << "masterVolume=1\nmuted=false\n";  // an older file: no host key
  }
  Settings old;
  old.hostAddress = "stale";
  assert(old.load(path));
  assert(old.hostAddress == "stale");  // missing key leaves the default alone
  Settings fresh;
  assert(fresh.load(path) && fresh.hostAddress.empty());

  Settings s;
  s.hostAddress = "100.64.0.10:1235";
  s.nameplates = true;
  assert(s.save(path));
  Settings back;
  assert(back.load(path));
  assert(back.hostAddress == "100.64.0.10:1235" && back.nameplates);
  // Saving a cleared field clears it.
  s.hostAddress.clear();
  assert(s.save(path));
  Settings cleared;
  cleared.hostAddress = "x";
  assert(cleared.load(path) && cleared.hostAddress.empty());
  // A hand-edited value with spaces around it is trimmed on load.
  {
    std::ofstream f(path);
    f << "host =   my-host  \n";
  }
  Settings spaced;
  assert(spaced.load(path) && spaced.hostAddress == "my-host");
  std::remove(path);
}

void pathHonoursTheEnvironment() {
  unsetenv("GAMBIT_SETTINGS_FILE");
  assert(Settings::path() == Settings::DEFAULT_FILENAME);
  setenv("GAMBIT_SETTINGS_FILE", "other_settings.ini", 1);
  assert(Settings::path() == "other_settings.ini");
  unsetenv("GAMBIT_SETTINGS_FILE");
}

}  // namespace

// The hero you last chose is remembered. (Finishing the tutorial is in the
// player profile now, test_player_profile.cpp; an old tutorial_done= line is
// ignored.)
void lastHeroIsSaved() {
  const char* path = "test_settings_hero.ini";
  Settings s;
  assert(s.lastHero == 0);
  s.lastHero = 8;
  assert(s.save(path));
  Settings back;
  assert(back.load(path) && back.lastHero == 8);
  std::remove(path);
}

// Cast sound layering: defaults match the audit's choice, the file round
// trips, and a hand-edited cap is clamped.
void castLayeringIsSavedAndClamped() {
  Settings d;
  assert(d.sfxCastTints == 1 && d.sfxCastBlip && d.sfxCastCap == 4);
  const char* path = "test_settings_cast_tmp.ini";
  {
    std::ofstream f(path);
    f << "sfx_tints=off\nsfx_blip=false\nsfx_cast_cap=99\n";
  }
  Settings s;
  assert(s.load(path));
  assert(s.sfxCastTints == 0 && !s.sfxCastBlip && s.sfxCastCap == 8);
  s.sfxCastTints = 2;
  s.sfxCastCap = 0;
  assert(s.save(path));
  Settings back;
  assert(back.load(path));
  assert(back.sfxCastTints == 2 && !back.sfxCastBlip && back.sfxCastCap == 0);
  std::remove(path);
}

int main() {
  castLayeringIsSavedAndClamped();
  lastHeroIsSaved();
  fullByDefault();
  slidersFollowAPerceptualCurve();
  masterScalesBothChannels();
  muteSilencesEverything();
  loadClampsAndRoundTrips();
  hostAddressIsSavedAndMissingKeyIsEmpty();
#ifndef _WIN32
  pathHonoursTheEnvironment();
#endif
  std::cout << "test_settings: all passed\n";
  return 0;
}
