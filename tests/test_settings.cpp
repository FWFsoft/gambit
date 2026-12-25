// Audio settings (Settings): the slider curve, master x channel, mute, and
// a hand-edited settings file clamped into range. See docs/design/SFX.md.

#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>

#include "PictureFit.h"
#include "Settings.h"

namespace {

bool near(float a, float b) { return std::abs(a - b) < 1e-4f; }

void fullByDefault() {
  Settings s;
  assert(near(s.musicGain(), 1.0f));
  assert(near(s.sfxGain(), 1.0f));
}

// The picture keeps its shape on any screen, and the cursor lands on what is
// drawn under it.
void pictureKeepsItsShape() {
  struct Screen { int w, h, x, y, picW, picH; };
  const Screen screens[] = {
      {1280, 720, 0, 0, 1280, 720},      {1920, 1080, 0, 0, 1920, 1080},
      {2560, 1080, 320, 0, 1920, 1080},  {3440, 1440, 440, 0, 2560, 1440},
      {1920, 1200, 0, 60, 1920, 1080},   {1280, 1024, 0, 152, 1280, 720},
      {1366, 768, 0, 0, 1366, 768},      {1080, 1920, 0, 656, 1080, 608}};
  for (const Screen& s : screens) {
    const PictureFit f = PictureFit::of(s.w, s.h);
    assert(f.x == s.x && f.y == s.y && f.w == s.picW && f.h == s.picH);
    assert(f.barred(s.w, s.h) == (s.x > 0 || s.y > 0));
    // Corners and centre of the picture are corners and centre of the layout.
    assert(f.layoutX(f.x) == 0 && f.layoutY(f.y) == 0);
    assert(f.layoutX(f.x + f.w - 1) >= 1278 && f.layoutY(f.y + f.h - 1) >= 718);
    assert(std::abs(f.layoutX(f.x + f.w / 2) - 640) <= 1);
    assert(std::abs(f.layoutY(f.y + f.h / 2) - 360) <= 1);
    // The window's own edges, over a bar or not, are the layout's edges, so
    // the unlocked camera scrolls there.
    assert(f.layoutX(0) == 0 && f.layoutX(s.w - 1) >= 1278);
    assert(f.layoutY(0) == 0 && f.layoutY(s.h - 1) >= 718);
  }
}

void cursorIsHeldOnlyWhereItScrolls() {
  assert(holdsCursor(true, false, false, false, true));
  assert(!holdsCursor(false, false, false, false, true));  // menu or pause
  assert(!holdsCursor(true, true, false, false, true));    // lobby
  assert(!holdsCursor(true, false, true, false, true));    // camera locked
  assert(!holdsCursor(true, false, false, true, true));    // controller
  assert(!holdsCursor(true, false, false, false, false));  // Alt+Tab
}

void fullscreenIsSaved() {
  const char* file = "test_settings_fullscreen.ini";
  Settings s;
  s.fullscreen = true;
  assert(s.save(file));
  Settings back;
  assert(!back.fullscreen && back.load(file) && back.fullscreen);
  std::remove(file);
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

int main() {
  fullByDefault();
  slidersFollowAPerceptualCurve();
  pictureKeepsItsShape();
  cursorIsHeldOnlyWhereItScrolls();
  fullscreenIsSaved();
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
