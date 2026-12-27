#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "Texture.h"

class TextureManager {
 public:
  static TextureManager& instance();

  // Get texture by path, loading it if not already cached
  Texture* get(const std::string& path);

  // Called after each texture read from disk. A run loads its whole cast in
  // one go, for many seconds: the client answers the server from here.
  std::function<void()> onLoaded;

  // Load these while a screen is up, without stopping it: a worker decodes
  // them, and uploadPrefetched(), called once a frame, puts one on the GPU.
  // In the browser (no threads) that call decodes one itself. get() still
  // loads at once whatever has not arrived.
  void prefetch(std::vector<std::string> paths);
  // Returns true while there is more to come.
  bool uploadPrefetched();
  // Stop the worker and drop what it holds. Call before SDL shuts down.
  void cancelPrefetch();

  // Clear all cached textures
  void clear();

 private:
  TextureManager() = default;
  ~TextureManager();
  TextureManager(const TextureManager&) = delete;
  TextureManager& operator=(const TextureManager&) = delete;

  std::unordered_map<std::string, std::unique_ptr<Texture>> textures;

  // Prefetching. `decoded` is guarded by prefetchMutex and kept short: a
  // sheet is up to 230 MB decoded.
  static constexpr size_t DECODED_AHEAD = 2;
  struct Decoded {
    std::string path;
    SDL_Surface* surface;  // null: could not be read
  };
  std::vector<std::string> wanted;
  size_t uploaded = 0;  // of `wanted`, in order
  std::deque<Decoded> decoded;
  std::mutex prefetchMutex;
  std::condition_variable prefetchRoom;
  std::atomic<bool> prefetchStop{false};
  std::thread prefetchWorker;
};
