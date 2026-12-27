#pragma once

#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#else
#include <glad/glad.h>
#endif

#include <string>

struct SDL_Surface;

class Texture {
 public:
  Texture();
  ~Texture();

  // Load texture from file (PNG, JPG, BMP, etc.)
  bool loadFromFile(const std::string& path);
  // The same from an already decoded image; frees it. `path` is for the log.
  bool loadFromSurface(SDL_Surface* surface, const std::string& path);

  // Create a simple 1x1 white texture (useful for colored rectangles)
  bool createWhitePixel();

  // Bind this texture for rendering
  void bind() const;

  // Linear filtering for smooth (non-pixel) art; nearest is the default.
  void setSmooth(bool smooth);

  // Smooth art often drawn smaller than it is: linear, with mipmaps.
  void setMipmapped();

  // Unbind texture
  static void unbind();

  // Getters
  GLuint getID() const { return textureID; }
  int getWidth() const { return width; }
  int getHeight() const { return height; }
  bool isLoaded() const { return textureID != 0; }

 private:
  GLuint textureID;
  int width;
  int height;
};
