#include "TextureManager.h"

#include <SDL2/SDL_image.h>

#include <cassert>

#include "Logger.h"

TextureManager& TextureManager::instance() {
  static TextureManager instance;
  return instance;
}

TextureManager::~TextureManager() { cancelPrefetch(); }

void TextureManager::prefetch(std::vector<std::string> paths) {
  cancelPrefetch();
  wanted = std::move(paths);
  uploaded = 0;
#ifndef __EMSCRIPTEN__
  // Here, so the two threads never set the PNG reader up at once.
  IMG_Init(IMG_INIT_PNG);
  prefetchStop = false;
  prefetchWorker = std::thread([this] {
    // `wanted` does not change while this runs.
    for (const std::string& path : wanted) {
      {
        std::unique_lock<std::mutex> lock(prefetchMutex);
        prefetchRoom.wait(lock, [this] {
          return prefetchStop || decoded.size() < DECODED_AHEAD;
        });
      }
      if (prefetchStop) return;
      SDL_Surface* surface = IMG_Load(path.c_str());
      std::lock_guard<std::mutex> lock(prefetchMutex);
      decoded.push_back({path, surface});
    }
  });
#endif
}

bool TextureManager::uploadPrefetched() {
  if (uploaded >= wanted.size()) return false;
#ifdef __EMSCRIPTEN__
  get(wanted[uploaded++]);
#else
  Decoded next;
  {
    std::lock_guard<std::mutex> lock(prefetchMutex);
    if (decoded.empty()) return true;
    next = decoded.front();
    decoded.pop_front();
  }
  prefetchRoom.notify_one();
  assert(next.path == wanted[uploaded]);
  uploaded++;
  if (textures.count(next.path) > 0) {
    SDL_FreeSurface(next.surface);  // get() was first
  } else if (next.surface) {
    auto texture = std::make_unique<Texture>();
    if (texture->loadFromSurface(next.surface, next.path)) {
      textures[next.path] = std::move(texture);
    }
  }  // else: get() reports it when it is asked for
#endif
  if (uploaded < wanted.size()) return true;
  cancelPrefetch();  // all in: the worker is done
  return false;
}

void TextureManager::cancelPrefetch() {
  {
    std::lock_guard<std::mutex> lock(prefetchMutex);
    prefetchStop = true;
  }
  prefetchRoom.notify_all();
  if (prefetchWorker.joinable()) prefetchWorker.join();
  for (const Decoded& d : decoded) SDL_FreeSurface(d.surface);
  decoded.clear();
  wanted.clear();
  uploaded = 0;
}

Texture* TextureManager::get(const std::string& path) {
  // Check if already cached
  auto it = textures.find(path);
  if (it != textures.end()) {
    return it->second.get();
  }

  // Load new texture
  auto texture = std::make_unique<Texture>();
  const bool loaded = texture->loadFromFile(path);
  if (onLoaded) onLoaded();
  if (!loaded) {
    Logger::error("TextureManager: Failed to load texture: " + path);
    return nullptr;
  }

  // Cache and return
  Texture* ptr = texture.get();
  textures[path] = std::move(texture);
  return ptr;
}

void TextureManager::clear() {
  textures.clear();
  Logger::info("TextureManager: Cleared all textures");
}
