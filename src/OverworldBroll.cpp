#include "OverworldBroll.h"

#include <chrono>

#include "Logger.h"
#include "TiledMap.h"

namespace {

double nowMs() {
  using namespace std::chrono;
  return duration<double, std::milli>(steady_clock::now().time_since_epoch())
      .count();
}

std::unique_ptr<TiledMap> loadPlanet() {
  auto map = std::make_unique<TiledMap>();
  if (!map->load(OverworldBroll::MAP_PATH)) return nullptr;
  return map;
}

}  // namespace

OverworldBroll::OverworldBroll() = default;
OverworldBroll::~OverworldBroll() = default;

void OverworldBroll::startLoad() {
  if (started) return;
  started = true;
#ifdef __EMSCRIPTEN__
  const double t0 = nowMs();
  loaded = loadPlanet();
  loadedMs = static_cast<float>(nowMs() - t0);
  failedLoad = !loaded;
  Logger::info("Overworld b-roll: loaded " + std::string(MAP_PATH) + " in " +
               std::to_string(static_cast<int>(loadedMs)) + " ms (in one go)");
#else
  startedAt = nowMs();
  pending = std::async(std::launch::async, loadPlanet);
#endif
}

bool OverworldBroll::ready() {
#ifndef __EMSCRIPTEN__
  if (pending.valid() &&
      pending.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    loaded = pending.get();
    loadedMs = static_cast<float>(nowMs() - startedAt);
    failedLoad = !loaded;
    Logger::info("Overworld b-roll: loaded " + std::string(MAP_PATH) + " in " +
                 std::to_string(static_cast<int>(loadedMs)) +
                 " ms (on a worker thread)");
  }
#endif
  return loaded != nullptr;
}

void OverworldBroll::release() {
#ifndef __EMSCRIPTEN__
  // A load still running is waited for: its thread holds the map.
  if (pending.valid()) pending.wait();
  pending = std::future<std::unique_ptr<TiledMap>>();
#endif
  loaded.reset();
  started = false;
  failedLoad = false;
  loadedMs = 0.0f;
}
