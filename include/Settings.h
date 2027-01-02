#pragma once

#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <string>

struct Settings {
  // Audio settings
  float masterVolume = 1.0f;
  float musicVolume = 1.0f;
  float sfxVolume = 1.0f;
  bool muted = false;
  // Cast sound layering (docs/design/SFX.md "Decluttering"; the defaults
  // match AbilitySounds::Mix, which test_ability_sounds checks):
  // theme tint on casts: 0 off, 1 your own casts only, 2 everyone's.
  int sfxCastTints = 1;
  // The generic blip for a cast that draws nothing (buffs, stances).
  bool sfxCastBlip = true;
  // Most cast sounds ringing at once; teammates' over it are dropped, yours
  // never are. 0 = no cap.
  int sfxCastCap = 4;

  // Graphics settings
  int windowWidth = 1280;
  int windowHeight = 960;
  bool fullscreen = false;
  bool vsync = true;

  // Controls: false = classic (League-style click to move, the default),
  // true = modern (WASD; a swing roots you until it ends).
  bool modernControls = false;
  // MILES: a right-click cancels the line he is typing (off: it does
  // nothing until the line is done).
  bool terminalRightClickCancels = false;
  // Nameplates: health bars and names over heads (Z toggles; off by default).
  bool nameplates = false;
  // Reduce flashes and shake: no impact frames, a third of the screen shake
  // (include/ImpactFrame.h, LookConfig CALM_SHAKE). Saved as reduce_flashes=.
  bool reduceFlashes = false;

  // Text language: assets/text/<language>.txt over en.txt (include/Text.h).
  // Read once at startup.
  std::string language = "en";

  // Direct (the lobby): the host to join, as typed in Settings: an IPv4
  // address or host name, with an optional :port (include/HostAddress.h).
  // Empty until the player sets one. Saved as host=.
  std::string hostAddress;

  // The hero you chose or last played (a CharacterRegistry id, 0 for none): who
  // you are at the camp's fire. Saved as last_hero=.
  int lastHero = 0;

  // Admin mode (include/AdminMode.h): start a hosted run with fewer than four
  // humans. Hand-edited only, no menu; written back only when on, so a
  // tester's file never mentions it. Saved as admin=.
  bool admin = false;

  // What the audio systems apply (0..1): the sliders through a perceptual
  // curve, master times the channel, 0 when muted. docs/design/SFX.md.
  float musicGain() const { return gain(musicVolume); }
  float sfxGain() const { return gain(sfxVolume); }

  // A slider position (0..1) to an amplitude. Squared, so the middle of the
  // slider sounds about half as loud (-12 dB) rather than barely quieter.
  static float perceived(float slider) {
    float s = std::clamp(slider, 0.0f, 1.0f);
    return s * s;
  }

  // Save/Load
  bool load(const std::string& filename);
  bool save(const std::string& filename) const;

  // Default filename
  static constexpr const char* DEFAULT_FILENAME = "settings.ini";

  // Where this client reads and writes settings: GAMBIT_SETTINGS_FILE if
  // set (several clients on one machine, each with its own), else
  // DEFAULT_FILENAME in the working directory (next to Client.exe on
  // Windows, where the zip is unpacked).
  static std::string path() {
    const char* forced = std::getenv("GAMBIT_SETTINGS_FILE");
    return forced && *forced ? forced : DEFAULT_FILENAME;
  }

 private:
  float gain(float channel) const {
    if (muted) return 0.0f;
    float g = perceived(masterVolume) * perceived(channel);
    assert(g >= 0.0f && g <= 1.0f);
    return g;
  }
};
