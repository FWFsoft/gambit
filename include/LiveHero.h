#pragma once

#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#else
#include <glad/glad.h>
#endif

#include <imgui.h>

#include <array>
#include <deque>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class Texture;

// Heroes drawn live in 3D, in the look of the hero look lab (docs/design/
// TOON_LINES.md, DECISIONS.md "Live 3D heroes get one splash colour grade").
// The shaders are the lab's own, copied word for word: the Meshy model
// skinned on our Mixamo skeleton, the Arc System Works inverse-hull outline
// (width per body part, a fixed share of the screen's height), hard-edged
// key and fill tones, a self shadow from a shadow map, and the splash grade.
//
// The art comes from tools/sprite_forge/live_export.py: assets/live/<Name>.live
// (mesh, skeleton, clips) and <Name>.png (the texture). A hero without one, or
// whose live art lacks one of its sprite clips, is drawn from its sprite sheet.
//
// The shaders work in the lab's space (three.js: y up, the camera looking
// down -z), so the lab's lights, window and room numbers carry over as they
// are. The model's own space is z up, facing -y; three = (x, z, -y).
class LiveHeroes {
public:
  // In-game: ArenaView decides everything a sprite frame needs (which clip,
  // how far in, which way the hero faces, where the feet are) and queue()
  // puts a callback into the ImGui draw list at the hero's place in the
  // depth order.
  struct Draw {
    std::string actor;
    std::string clip;
    float progress = 0.0f; // 0..1 through the clip
    bool loop = true;
    float yawDeg = 0.0f; // 0 faces the camera (screen down), 90 faces east
    ImVec2 feet;         // layout pixels, before the world zoom and shake
    float pixelsPerMetre = 0.0f;    // layout pixels, before the zoom
    unsigned int tint = 0xFFFFFFFF; // ImU32: multiplies the body, alpha fades
    unsigned int outline = 0;       // ImU32: the line in this colour, if set
    bool shadow = true;             // its shadow on the ground
  };

  // A camera in the lab's space. Column-major matrices, as GL takes them.
  struct View {
    float view[16];
    float proj[16];
    bool perspective = false;
    float tanHalf = 0.0f;   // perspective: tan(vertical FOV / 2)
    float orthoHalf = 0.0f; // orthographic: half the view's height, metres
  };
  // The light in the lab's space.
  struct Light {
    float key[3];        // toward the key light
    float target[3];     // where the shadow map looks
    bool blinds = false; // the lab's window and slats
    float slatTan = 0.0f;
    bool groundShadow = false; // in game: a flat shadow on the floor
  };

  // The techniques of the look lab, each one a switch, named and ordered as
  // the lab's panel (every one approved by eye, 2026-12-29). All on is the
  // look; turning one off is for checking what it does. Shared by every
  // LiveHeroes and the film finish; the look lab scene toggles them.
  struct Techniques {
    bool outline = true;    // inverse hull outline (ASW 23-28)
    bool hullSmooth = true; // separate smooth normals for the hull (ASW 57-61)
    bool perPart = true;    // width per body part (ASW 49-51)
    bool camWidth = true;   // width follows the camera (ASW 43-46)
    bool toon = true;       // hard-edged tones
    bool fill = true;       // room fill light
    bool blinds = true; // light through the blinds (where a scene has a window)
    bool cast = true;   // cast shadows (shadow map)
    bool room = true;   // painted room (the look lab scene)
    bool grade = true;  // splash colour grade
    bool film = true;   // film finish
  };
  static Techniques &techniques();
  // The debug panel of those switches (F3 in game, always in the look lab).
  static bool &panelOpen();
  struct Stats {
    int figures = 0, most = 0, frames = 0;
    float worstMs = 0.0f;
  };
  static Stats &stats();
  static void techniquesPanel();

  // The look lab's camera at its splash framing, for a hero this tall, and
  // the lab's light (yaw -38, pitch 20, slats at -15 degrees).
  static View labCamera(float heroHeight, float aspect);
  static Light labLight();

  LiveHeroes() = default;
  ~LiveHeroes();
  LiveHeroes(const LiveHeroes &) = delete;
  LiveHeroes &operator=(const LiveHeroes &) = delete;

  // Whether this actor has live art with this clip. Loads the file the
  // first time an actor is asked for.
  bool has(const std::string &actor, const std::string &clip);
  // Whether this actor's live art has every one of these clips. A hero is
  // drawn live only when all of its sprite clips are covered, so it never
  // flips between 3D and sprite mid-fight. Cached per actor.
  bool covers(const std::string &actor, const std::vector<std::string> &clips);

  // Call once per frame before any queue(): drops last frame's draws.
  void beginFrame();
  // How the world layer is finally placed (applied after layout, like the
  // vertex pass in ArenaView::renderWorld). Read when the callbacks run.
  void setView(float zoom, ImVec2 centre, ImVec2 shake);
  void queue(ImDrawList *dl, const Draw &draw);

  // The look lab scene (LookLab.cpp): the hero in the lab's room, drawn into
  // the bound framebuffer (which needs a depth buffer) at the bound viewport.
  // `frame` is the clip frame (fractional), as the lab's Frame slider.
  bool drawLab(const std::string &actor, const std::string &clip, float frame,
               float yawDeg, const View &view, const Light &light, bool room);
  // The hero's standing height in metres (0 if it has no live art).
  float heightOf(const std::string &actor);
  // A clip's length in frames (0 if missing).
  int framesOf(const std::string &actor, const std::string &clip);

private:
  struct Clip {
    float fps = 30.0f;
    int frames = 0;
    // frames x (root height, root quat xyzw), then frames x joints x quat
    std::vector<float> root;
    std::vector<float> quats;
  };
  struct Model {
    bool failed = false;
    int corners = 0, indices = 0, joints = 0;
    float height = 0.0f;
    std::vector<int> parent;
    std::vector<std::array<float, 3>> rest; // joint rest positions
    std::unordered_map<std::string, Clip> clips;
    std::vector<unsigned char> vertexData; // uploaded, then freed
    std::vector<unsigned int> indexData;
    GLuint vao = 0, vbo = 0, ebo = 0;
    std::unique_ptr<Texture> texture;
    std::string texturePath;
    ~Model();
  };
  struct Queued {
    LiveHeroes *owner;
    Draw draw;
  };

  Model *model(const std::string &actor);
  bool load(const std::string &actor, Model &m);
  bool upload(Model &m);
  bool ensureGl();
  void ensureTargets(int width, int height);
  void render(const Draw &draw);
  // How the game colours one draw (Draw::tint, Draw::outline).
  struct Paint {
    float tint[3] = {1.0f, 1.0f, 1.0f};
    float alpha = 1.0f;
    float line[3] = {0.045f, 0.035f, 0.045f}; // the lab's hullMat ink
    float lineWidth = 1.0f;
  };
  // Poses the hero at `frame` (clip frames, fractional) and draws, into the
  // framebuffer `target` at the viewport (x, y, w, h): the shadow map first,
  // then [the room], [the ground shadow], the hull and the body.
  void drawHero(Model &m, const Clip &clip, float frame, bool loop,
                float yawDeg, const View &view, const Light &light, bool room,
                const Paint &paint, GLuint target, const int viewport[4]);
  // The joint matrices (3 rows of 4 each) for this pose.
  void pose(const Model &m, const Clip &clip, float frame, bool loop,
            std::vector<float> &rows) const;

  bool enabled = true;
  std::unordered_map<std::string, std::unique_ptr<Model>> models;
  std::unordered_map<std::string, bool> covered;
  std::deque<Queued> queued;
  float zoom = 1.0f;
  ImVec2 centre{0.0f, 0.0f}, shake{0.0f, 0.0f};

  bool glReady = false, glFailed = false;
  GLuint program = 0; // one program, several passes (uPass)
  GLuint compositeProgram = 0, quadVao = 0, quadVbo = 0;
  GLuint roomVao = 0, roomVbo = 0;
  GLuint shadowFbo = 0, shadowDepth = 0;
  GLuint msFbo = 0, msColor = 0, msDepth = 0;
  GLuint resolveFbo = 0, resolveColor = 0;
  int targetW = 0, targetH = 0;
  std::vector<float> rows;
};
