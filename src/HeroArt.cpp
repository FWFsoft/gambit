#include "HeroArt.h"

#include <SDL2/SDL_image.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <tuple>

#include "ImageResize.h"
#include "Logger.h"
#include "Texture.h"
#include "TextureManager.h"

namespace HeroArt {

namespace {

const std::string ICONS = "assets/home/icons/",
                  SPLASHES = "assets/home/splash/";

struct Kept {
  std::unique_ptr<Texture> texture;  // null: the file could not be read
  uint64_t used = 0;
};
using Key = std::tuple<std::string, int, int>;
// A window has only a few sizes; dragging its edge makes many.
constexpr size_t MOST_KEPT = 48;

std::unique_ptr<Texture> make(const std::string &path, int w, int h) {
  SDL_Surface *read = IMG_Load(path.c_str());
  if (!read) {
    Logger::error("Hero art: " + path + ": " + IMG_GetError());
    return nullptr;
  }
  SDL_Surface *rgba = SDL_ConvertSurfaceFormat(read, SDL_PIXELFORMAT_RGBA32, 0);
  SDL_FreeSurface(read);
  if (!rgba) return nullptr;
  ImageResize::Image full{rgba->w, rgba->h, {}};
  const size_t row = static_cast<size_t>(rgba->w) * 4;
  full.rgba.resize(row * rgba->h);
  for (int y = 0; y < rgba->h; y++) {
    std::memcpy(&full.rgba[row * y],
                static_cast<const uint8_t *>(rgba->pixels) + y * rgba->pitch,
                row);
  }
  SDL_FreeSurface(rgba);
  ImageResize::Image sized = ImageResize::resize(full, w, h);
  SDL_Surface *out =
      SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
  if (!out) return nullptr;
  for (int y = 0; y < h; y++) {
    std::memcpy(static_cast<uint8_t *>(out->pixels) + y * out->pitch,
                &sized.rgba[static_cast<size_t>(w) * 4 * y],
                static_cast<size_t>(w) * 4);
  }
  auto texture = std::make_unique<Texture>();
  if (!texture->loadFromSurface(out, path)) return nullptr;
  texture->setSmooth(true);
  return texture;
}

ImTextureID sized(const std::string &path, float w, float h) {
  static std::map<Key, Kept> kept;
  static uint64_t clock = 0;
  const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
  const int pw = std::max(1, static_cast<int>(std::lround(w * scale.x)));
  const int ph = std::max(1, static_cast<int>(std::lround(h * scale.y)));
  const Key key{path, pw, ph};
  auto it = kept.find(key);
  if (it == kept.end()) {
    if (kept.size() >= MOST_KEPT) {
      // The draw lists of this frame may still hold recent ones; the oldest
      // of 48 is not on screen.
      kept.erase(std::min_element(kept.begin(), kept.end(),
                                  [](const auto &a, const auto &b) {
                                    return a.second.used < b.second.used;
                                  }));
    }
    it = kept.emplace(key, Kept{make(path, pw, ph)}).first;
  }
  it->second.used = ++clock;
  const Texture *t = it->second.texture.get();
  return t ? (ImTextureID)(intptr_t)t->getID() : 0;
}

bool exists(const std::string &path) {
  static std::map<std::string, bool> known;
  auto it = known.find(path);
  if (it == known.end()) {
    it = known.emplace(path, std::filesystem::exists(path)).first;
  }
  return it->second;
}

}  // namespace

bool hasIcon(const std::string &hero) { return exists(ICONS + hero + ".jpg"); }

ImTextureID icon(const std::string &hero, float side) {
  return hasIcon(hero) ? sized(ICONS + hero + ".jpg", side, side) : 0;
}

ImTextureID splash(const std::string &hero, float w, float h) {
  return picture(SPLASHES + hero + ".jpg", w, h);
}

ImTextureID picture(const std::string &path, float w, float h) {
  return exists(path) ? sized(path, w, h) : 0;
}

ImVec2 snap(ImVec2 at) {
  const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
  return ImVec2(std::round(at.x * scale.x) / scale.x,
                std::round(at.y * scale.y) / scale.y);
}

bool drawFace(ImDrawList *list, const std::string &hero, ImVec2 at, float side,
              ImU32 tint, float rounding) {
  if (const ImTextureID made = icon(hero, side)) {
    at = snap(at);
    list->AddImageRounded(made, at, ImVec2(at.x + side, at.y + side),
                          ImVec2(0, 0), ImVec2(1, 1), tint, rounding);
    return true;
  }
  const std::string card = "assets/portraits/" + hero + ".png";
  if (!exists(card)) return false;
  Texture *t = TextureManager::instance().get(card);
  if (!t || !t->isLoaded()) return false;
  static std::map<std::string, bool> smoothed;  // each card once
  if (smoothed.emplace(hero, true).second) t->setMipmapped();
  list->AddImageRounded((ImTextureID)(intptr_t)t->getID(), at,
                        ImVec2(at.x + side, at.y + side), ImVec2(0.22f, 0.02f),
                        ImVec2(0.78f, 0.50f), tint, rounding);
  return true;
}

}  // namespace HeroArt
