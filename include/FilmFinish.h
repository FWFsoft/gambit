#pragma once

#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#else
#include <glad/glad.h>
#endif

// The film finish of the hero look lab (DECISIONS.md 2026-12-29), word for
// word: CampScene's film filter as the lab runs it. A soft line with colour
// spreading slightly past it, glow round bright things, printed blacks and
// cream whites, cool shadows and warm lights, a vignette, fine grain that
// changes 8 times a second with a short blend, and about one tiny white
// speck a second.
//
// apply() draws `source` through the finish onto whatever framebuffer and
// viewport are bound.
class FilmFinish {
public:
  FilmFinish() = default;
  ~FilmFinish();
  FilmFinish(const FilmFinish &) = delete;
  FilmFinish &operator=(const FilmFinish &) = delete;

  // `width` and `height` are the source's size in pixels; `seconds` runs on.
  void apply(GLuint source, int width, int height, float seconds);

private:
  bool ensure();
  bool ready = false, failed = false;
  GLuint program = 0, vao = 0, grain = 0;
  GLint sceneAt = -1, grainAt = -1, pxAt = -1, timeAt = -1;
};
