#pragma once

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

#include "Texture.h"

class TextureManager {
 public:
  static TextureManager& instance();

  // Get texture by path, loading it if not already cached
  Texture* get(const std::string& path);

  // Called after each texture read from disk. A run loads its whole cast in
  // one go, for many seconds: the client answers the server from here.
  std::function<void()> onLoaded;

  // Clear all cached textures
  void clear();

 private:
  TextureManager() = default;
  ~TextureManager() = default;
  TextureManager(const TextureManager&) = delete;
  TextureManager& operator=(const TextureManager&) = delete;

  std::unordered_map<std::string, std::unique_ptr<Texture>> textures;
};
