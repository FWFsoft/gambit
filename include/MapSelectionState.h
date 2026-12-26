#pragma once

#include <string>

// The map an instance run plays unless --map names another. The first
// version, assets/maps/instance0.tmx, still loads by name.
inline constexpr const char* INSTANCE_MAP = "assets/maps/instance0_rooms.tmx";

// Client-side state for map selection
// Stores the selected map path for use when starting the game
class MapSelectionState {
 public:
  static MapSelectionState& instance();

  std::string getSelectedMapPath() const { return selectedMapPath; }
  void setSelectedMap(const std::string& path) { selectedMapPath = path; }
  bool hasSelection() const { return !selectedMapPath.empty(); }
  void reset() { selectedMapPath = ""; }

 private:
  MapSelectionState() : selectedMapPath("assets/maps/planet.tmx") {}
  std::string selectedMapPath;  // Default to the planet (arena.tmx: the old prototype)
};
