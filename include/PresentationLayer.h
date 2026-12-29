#pragma once

#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#else
#include <glad/glad.h>
#endif

#include <functional>
#include <vector>

#include "Camera.h"
#include "FilmFinish.h"
#include "config/LookConfig.h"

// The presentation layer of the art direction ("inked heroes on a dark
// world", docs/design/ART_DIRECTION.md): the world is drawn into an
// offscreen scene target, the floor is lit from a low-resolution light map,
// and the scene is resolved to the screen with bloom and a mild grade. The
// HUD is drawn after the resolve and is never touched.
//
// One frame:
//   beginScene()   RenderSystem, before the tiles: draws the light map,
//                  binds and clears the scene target.
//   ... tiles (TileRenderer reads the light map), then the world layer of
//       ArenaView, which marks what is light with blendGlow()/blendMatte().
//   resolve()      once, after the world and before the HUD.
//
// Only what was drawn as light blooms: the scene's alpha channel is an
// emissive mask (blendGlow writes coverage into it, blendMatte erases it),
// so sprites stay crisp and effects glow.
//
// Every strength is a constant in include/config/LookConfig.h.
class PresentationLayer {
public:
  // A pool of light on the ground, in world coordinates. `strength` is how
  // many times brighter the floor gets at the centre.
  struct LightPool {
    float x, y, radius;
    float r, g, b;
    float strength;
    // Height / width on screen. Light on the isometric floor is squashed
    // 2:1; sight (a circle in world space) is not.
    float squash = Config::Look::LIGHT_POOL_SQUASH;
  };
  // LookStudy "air": the place's colour and the time, set every frame.
  void setAir(float r, float g, float b, float seconds) {
    airPlace[0] = r;
    airPlace[1] = g;
    airPlace[2] = b;
    airPlace[3] = seconds;
  }
  using LightProvider = std::function<void(std::vector<LightPool> &)>;

  PresentationLayer();
  ~PresentationLayer();
  PresentationLayer(const PresentationLayer &) = delete;
  PresentationLayer &operator=(const PresentationLayer &) = delete;

  // Off draws the game as it was before the look (for comparisons).
  // Takes effect at the next beginScene.
  void setEnabled(bool on) { wantEnabled = on; }
  void toggle() { wantEnabled = !wantEnabled; }
  bool isEnabled() const { return enabled; }

  // Asked once per frame for the pools to draw.
  void setLightProvider(LightProvider provider) {
    lightProvider = std::move(provider);
  }

  // Returns true when the scene target is bound (the look is on). The
  // caller clears; alpha must be cleared to 0.
  bool beginScene(const Camera &camera);
  bool sceneOpen() const { return open; }
  // The resolve is queued into an ImGui draw list by whoever draws the
  // world; this lets UISystem queue it when nobody did.
  void markResolveQueued() { queued = true; }
  bool resolveQueued() const { return queued; }
  // Bloom, vignette and grade to the default framebuffer. Leaves the
  // default framebuffer bound.
  void resolve();

  // For the floor shader.
  void bindLightMap(int textureUnit) const;
  float targetWidth() const { return static_cast<float>(width); }
  float targetHeight() const { return static_cast<float>(height); }

  // True when the scene keeps colour above 1 (a 16-bit float target).
  // SpellFx then leaves its hot cores above 1 for the glow to see.
  static bool hdr() { return floatTargets; }

  // White with a soft radial alpha falloff: contact shadows.
  GLuint softBlobTexture() const { return blobTexture; }

  // Blend states for the scene target. Glow is the normal alpha blend and
  // also writes coverage to the emissive mask; matte erases the mask.
  static void blendGlow();
  static void blendMatte();
  // Light added on top (a hovered creature's glow): adds colour and
  // emissive coverage, so it also blooms. Works with the look off too.
  static void blendAdd();

  // A line of light around a sprite's silhouette (the selected target's
  // rim). Drawn as an ImGui draw callback with an OutlineParams copied into
  // the draw list, followed by the sprite's quad grown by the line's width
  // (its UVs grown to match), then ImDrawCallback_ResetRenderState. The
  // callback swaps ImGui's shader for an edge shader: it lights the pixels
  // just outside where the sprite's own alpha is, in the vertex colour, and
  // nothing inside, so the body itself is untouched. Works with the look on
  // (it is drawn as glow and blooms) or off.
  struct OutlineParams {
    float u0, v0, u1, v1; // the sprite's cell in its texture (no bleeding)
    float radiusTexels;   // how thick the line is, in texels
    bool glow;            // the look is on: write emissive coverage
  };
  static void outlineCallback(const struct ImDrawList *list,
                              const struct ImDrawCmd *cmd);

private:
  struct Target {
    GLuint fbo = 0, texture = 0;
    int w = 0, h = 0;
  };

  bool enabled = true;
  bool wantEnabled = true;
  bool open = false;
  bool queued = false;
  int width = 0, height = 0;
  LightProvider lightProvider;
  std::vector<LightPool> pools;
  std::vector<float> poolVertices;

  Target scene, lightMap, bloomNear, bloomNearTmp, bloomWide, bloomWideTmp;
  // The third, widest glow: only what is brighter than white (LookConfig).
  Target bloomHalo, bloomHaloTmp;
  // The world after the grade, before the film finish (the hero look lab's
  // last pass, LiveHeroes::Techniques::film).
  Target graded;
  FilmFinish film;
  double filmEpoch = 0.0;
  GLuint blobTexture = 0;
  GLuint fullscreenVAO = 0;
  GLuint poolVAO = 0, poolVBO = 0;
  GLuint poolProgram = 0, brightProgram = 0, blurProgram = 0,
         compositeProgram = 0;
  GLint brightTexel = -1, blurStep = -1, brightExcess = -1,
        compositeGlowOn = -1;
  // The scene and glow targets are 16-bit float where the GL can draw into
  // them (effects keep their heat above 1); 8-bit otherwise.
  static bool floatTargets;

  void ensureTargets(int w, int h);
  static void createTarget(Target &target, int w, int h);
  static void destroyTarget(Target &target);
  void createBlobTexture();
  void renderLightMap(const Camera &camera);
  void drawFullscreen(const Target &destination) const;
  float airCamera[4] = {0, 0, 1, 1};
  float airPlace[4] = {0.6f, 0.7f, 1.0f, 0.0f};
};
