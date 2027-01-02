#include "Settings.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "Logger.h"

bool Settings::load(const std::string& filename) {
  std::ifstream file(filename);
  if (!file.is_open()) {
    Logger::info("Settings file not found, using defaults: " + filename);
    return false;
  }

  std::string line;
  while (std::getline(file, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();  // CRLF
    // Skip comments and empty lines
    if (line.empty() || line[0] == '#' || line[0] == ';') {
      continue;
    }

    // Parse key=value
    size_t pos = line.find('=');
    if (pos == std::string::npos) {
      continue;
    }

    std::string key = line.substr(0, pos);
    std::string value = line.substr(pos + 1);

    // Trim whitespace
    key.erase(0, key.find_first_not_of(" \t"));
    key.erase(key.find_last_not_of(" \t") + 1);
    value.erase(0, value.find_first_not_of(" \t"));
    value.erase(value.find_last_not_of(" \t") + 1);

    // Audio settings
    if (key == "masterVolume") {
      masterVolume = std::stof(value);
    } else if (key == "musicVolume") {
      musicVolume = std::stof(value);
    } else if (key == "sfxVolume") {
      sfxVolume = std::stof(value);
    } else if (key == "muted") {
      muted = (value == "true" || value == "1");
    } else if (key == "sfx_tints") {
      sfxCastTints = value == "off" ? 0 : value == "all" ? 2 : 1;
    } else if (key == "sfx_blip") {
      sfxCastBlip = (value == "true" || value == "1");
    } else if (key == "sfx_cast_cap") {
      sfxCastCap = std::clamp(std::atoi(value.c_str()), 0, 8);
    }
    // Graphics settings
    else if (key == "windowWidth") {
      windowWidth = std::stoi(value);
    } else if (key == "windowHeight") {
      windowHeight = std::stoi(value);
    } else if (key == "fullscreen") {
      fullscreen = (value == "true" || value == "1");
    } else if (key == "vsync") {
      vsync = (value == "true" || value == "1");
    }
    // Controls
    else if (key == "controls") {
      modernControls = (value == "modern");
    } else if (key == "terminal_rmb_cancels") {
      terminalRightClickCancels = (value == "true" || value == "1");
    } else if (key == "nameplates") {
      nameplates = (value == "true" || value == "1");
    } else if (key == "reduce_flashes") {
      reduceFlashes = (value == "true" || value == "1");
    }
    // Direct
    else if (key == "host") {
      hostAddress = value;
    } else if (key == "last_hero") {
      lastHero = std::atoi(value.c_str());  // 0 for anything else
    } else if (key == "admin") {
      admin = (value == "true" || value == "1");
    }
    // Text
    else if (key == "language") {
      language = value.empty() ? "en" : value;
    }
  }

  // A hand-edited file must not push audio out of range.
  masterVolume = std::clamp(masterVolume, 0.0f, 1.0f);
  musicVolume = std::clamp(musicVolume, 0.0f, 1.0f);
  sfxVolume = std::clamp(sfxVolume, 0.0f, 1.0f);

  Logger::info("Settings loaded from: " + filename);
  return true;
}

bool Settings::save(const std::string& filename) const {
  std::ofstream file(filename);
  if (!file.is_open()) {
    Logger::error("Failed to save settings: " + filename);
    return false;
  }

  file << "# Gambit Settings\n\n";

  file << "# Audio\n";
  file << "masterVolume=" << masterVolume << "\n";
  file << "musicVolume=" << musicVolume << "\n";
  file << "sfxVolume=" << sfxVolume << "\n";
  file << "muted=" << (muted ? "true" : "false") << "\n";
  file << "# Cast sounds: sfx_tints = off | mine | all; sfx_cast_cap 0 = no "
          "cap\n";
  file << "sfx_tints="
       << (sfxCastTints == 0   ? "off"
           : sfxCastTints == 2 ? "all"
                               : "mine")
       << "\n";
  file << "sfx_blip=" << (sfxCastBlip ? "true" : "false") << "\n";
  file << "sfx_cast_cap=" << sfxCastCap << "\n\n";

  file << "# Graphics\n";
  file << "windowWidth=" << windowWidth << "\n";
  file << "windowHeight=" << windowHeight << "\n";
  file << "fullscreen=" << (fullscreen ? "true" : "false") << "\n";
  file << "vsync=" << (vsync ? "true" : "false") << "\n\n";

  file << "# Controls: classic (click to move) or modern (WASD)\n";
  file << "controls=" << (modernControls ? "modern" : "classic") << "\n";
  file << "terminal_rmb_cancels="
       << (terminalRightClickCancels ? "true" : "false") << "\n";
  file << "nameplates=" << (nameplates ? "true" : "false") << "\n";
  file << "reduce_flashes=" << (reduceFlashes ? "true" : "false") << "\n\n";

  file
      << "# Direct: the host to join from the lobby (address or name[:port])\n";
  file << "host=" << hostAddress << "\n\n";

  file << "# The hero you play, at the fire on the home screen\n";
  file << "last_hero=" << lastHero << "\n\n";

  if (admin)
    file << "# Admin mode: start a hosted run with 1 to 3 "
            "players\nadmin=true\n\n";

  file << "# Text: assets/text/<language>.txt (en is always the fallback)\n";
  file << "language=" << language << "\n";

  Logger::info("Settings saved to: " + filename);
  return true;
}
