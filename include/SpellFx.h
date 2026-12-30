#pragma once

#include <cassert>

#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#else
#include <glad/glad.h>
#endif

#include <cstdint>
#include <utility>
#include <vector>

struct ImDrawList;
struct ImDrawCmd;

// Ability effects drawn by a shader: hard cel tones and ink over moving
// noise, instead of ImGui's flat circles and lines ("inked heroes on a dark
// world", docs/design/ART_DIRECTION.md; the craft notes and how to add a move
// are in docs/design/SPELL_FX.md).
//
// It is an immediate-mode batch. While ArenaView draws the world, a move adds
// shapes in the same layout coordinates as every sprite, then flush() queues
// them into the ImGui draw list, so they sort with the bodies around them.
// Nothing is remembered between frames: a move is a pure function of its age.
//
// One vertex buffer, one shader, one premultiplied blend for every shape, so
// light, solid colour and ink can overlap in one batch. What is bright blooms
// (PresentationLayer's emissive mask).
class SpellFx {
 public:
  enum class Kind : uint8_t {
    Ring,   // a torn shock ring. extra: thickness 0..1
    Blob,   // one tone of a puff; use puffs()
    Star,   // a contact star. extra: points
    Glow,   // soft light, no edge
    Spark,  // a long diamond. extra: how hot 0..1
    Rock,   // a chip of stone. extra: spin
    Crack,  // broken floor. extra: how hot 0..1
    Hole,   // a rift full of stars
    Hand,   // the void hand. extra: 0 open .. 1 fist
    Tiger,  // a striped smear along a strip. extra: stripe count, 0 for none
    Brush,  // one dry brush stroke. extra: tone 0..3, -1 for ink
    Wrap,   // a loose strip of hand wrap. extra: weave repeats
    Wave,   // a clean ring of sound, no torn edge. extra: thickness 0..1
    Cone    // a solid blast along a strip: hot front, ink rim. extra: stripes
  };
  // Four hard tones each, in SpellFx.cpp.
  // Amber: Wade's lead hand. Air: his rear hand, wraps and sweat. Bruise: body
  // shots and Worn Down. Gold: a payoff (a counter, a finished combo, The
  // Final Round). Abyss: Valthor. Smoke: dust, for everyone. Ember: Mina's
  // blast cashing Penalty in; in the air only, red on the floor is an enemy's.
  // Blood: Volgore's, dark and wet where Ember burns; in the air only too.
  enum class Palette : uint8_t {
    Amber,
    Abyss,
    Smoke,
    Air,
    Bruise,
    Gold,
    Ember,
    Blood
  };

  struct Look {
    float erosion = 0.0f;  // 0 whole .. about 1.2 eaten away
    float alpha = 1.0f;
    float seed = 0.0f;
    float extra = 0.0f;
    float additive = 0.0f;  // 0 covers what is behind it .. 1 only adds light
  };
  struct Point {
    float x, y;
  };
  struct Puff {
    float x, y, radius, erosion, seed;
  };

  SpellFx();
  ~SpellFx();
  SpellFx(const SpellFx&) = delete;
  SpellFx& operator=(const SpellFx&) = delete;

  // Once a frame, before anything is added. The camera keeps the stars in
  // rifts still while the shapes move over them.
  void begin(float cameraX, float cameraY, float seconds);
  // Once a frame, after the world is laid out: the zoom and shake ArenaView
  // applies to every ImGui vertex.
  void setView(float zoom, float shakeX, float shakeY);
  // Queues what was added since the last flush. `emissive`: the scene target
  // is bound (the look is on).
  void flush(ImDrawList* dl, bool emissive);

  // A quad of half size w x h turned by `angle`.
  void quad(float x, float y, float w, float h, float angle, Kind, Palette,
            const Look&);
  // The same, with everything below the line `floorY` cut off.
  void standing(float x, float y, float w, float h, float floorY, Kind, Palette,
                const Look&);
  // Lying on the floor (2:1).
  void ground(float x, float y, float radius, Kind, Palette, const Look&);
  // Along points, tail to head; halfWidth per point. `from`..`to` is the part
  // of the whole stroke these points are, when one stroke is drawn in pieces.
  void strip(const std::vector<Point>& points,
             const std::vector<float>& halfWidth, Kind, Palette, const Look&,
             float from = 0.0f, float to = 1.0f);

  // Strokes bursting out of a point: `length` long, over `arc` around `dir`.
  void burst(float x, float y, int count, Palette, float length, float inner,
             float width, float tone, float erosion, float seed,
             float dir = 0.0f, float arc = 6.2831853f);
  // Merged by tone, not by puff: all their ink, then all their shadow...
  void puffs(const std::vector<Puff>&, Palette, float alpha);
  // Drops or sparks thrown from a point, `seconds` ago.
  void sparks(float seconds, int count, float x, float y, Palette, float dir,
              float arc, float speed, float life, float gravity, float seed);

  static float hash(float n);

  // The palette's core tone (linear light, may be above 1): the impact
  // frame's floor colour comes from it. Same numbers as the shader's PAL.
  static void coreTone(Palette, float rgb[3]);

  // Clarity: another player's effects are drawn dimmer (LookConfig
  // ALLY_FX_ALPHA). Multiplies the alpha of everything added until reset.
  void setAlphaScale(float scale) {
    assert(scale > 0.0f && scale <= 1.0f);
    alphaScale = scale;
  }

  // What each flush covered, in layout pixels, in the order they were
  // queued: bodies under one are drawn again, faintly, on top of it.
  struct Cover {
    float x0, y0, x1, y1;
  };
  const std::vector<Cover>& covers() const { return coverList; }

 private:
  struct Vertex {
    float x, y, u, v;
    float erosion, alpha, seed, extra;
    float kind, palette, additive, unused;
  };
  struct Range {
    SpellFx* self;
    GLsizei first, count;
    bool emissive;
  };
  static void drawCallback(const ImDrawList*, const ImDrawCmd*);
  void draw(const Range&);
  void createNoise();
  void push(float x, float y, float u, float v, Kind, Palette, const Look&);

  std::vector<Vertex> vertices;
  std::vector<Cover> coverList;
  float alphaScale = 1.0f;
  size_t flushed = 0;
  bool uploaded = false;
  float camera[2] = {0, 0};
  float view[3] = {1, 0, 0};  // zoom, shake
  float seconds = 0.0f;
  GLuint program = 0, vao = 0, vbo = 0, noise = 0;
  GLint uDisplay = -1, uView = -1, uCamera = -1, uTime = -1;
};
