#pragma once

#include <memory>
#include <string>

#ifndef __EMSCRIPTEN__
#include <future>
#endif

class TiledMap;

// The open world the dungeon sits in, for the dungeon exit's b-roll
// (docs/design/DECISIONS.md, "Dungeon exit"). The b-roll is a scene nobody
// plays: it is drawn by the client from assets/maps/planet.tmx while the
// server holds the run in its ending. Neither the client nor the server can
// switch maps inside a running process (the map, its collision, terrain and
// render caches are made once at start-up), so this is a second, read-only
// TiledMap that is loaded when the exit opens, long before the b-roll needs
// it: on a worker thread on the desktop, and in one go in the browser
// (which has no threads).
class OverworldBroll {
 public:
  static constexpr const char* MAP_PATH = "assets/maps/planet.tmx";

  OverworldBroll();
  ~OverworldBroll();

  // Starts loading (once). Cheap to call every frame.
  void startLoad();
  // True once the map is there; picks the finished load up.
  bool ready();
  // The map, or null while it loads or if it could not.
  const TiledMap* map() const { return loaded.get(); }
  bool failed() const { return failedLoad; }
  // How long the load took, for the log and the PR; 0 until done.
  float loadMs() const { return loadedMs; }
  // Drops the map (memory) once the ending is over.
  void release();

 private:
  std::unique_ptr<TiledMap> loaded;
  bool started = false;
  bool failedLoad = false;
  float loadedMs = 0.0f;
#ifndef __EMSCRIPTEN__
  std::future<std::unique_ptr<TiledMap>> pending;
  double startedAt = 0.0;
#endif
};
