#include "TileRenderer.h"

#include <SDL2/SDL_image.h>

#include <algorithm>
#include <cassert>
#include <glm/gtc/matrix_transform.hpp>
#include <string>

#include "Letterbox.h"
#include "Logger.h"
#include "LookStudy.h"
#include "OpenGLUtils.h"
#include "PresentationLayer.h"
#include "ShaderCompat.h"
#include "TextureManager.h"
#include "config/LookConfig.h"
#include "config/ScreenConfig.h"
#include "config/TileConfig.h"

// Batch tile vertex shader
const char* batchTileVertexShader = GAMBIT_GLSL_VERSION
    R"(
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aTexCoord;
layout (location = 2) in float aShade;
layout (location = 3) in vec3 aGround;  // grid x, grid y, material layer

out vec2 TexCoord;
out float Shade;
out vec3 Ground;

uniform mat4 projection;
uniform vec2 cameraPos;
uniform vec2 screenCenter;
uniform float zoom;

void main() {
    TexCoord = aTexCoord;
    Shade = aShade;
    Ground = aGround;

    // gridToWorld already converted to isometric, so just apply the camera
    // offset and magnify around the screen centre
    float screenX = (aPos.x - cameraPos.x) * zoom + screenCenter.x;
    float screenY = (aPos.y - cameraPos.y) * zoom + screenCenter.y;

    gl_Position = projection * vec4(screenX, screenY, 0.0, 1.0);
}
)";

// Batch tile fragment shader.
// World values (docs/design/ART_DIRECTION.md, "The look"): the floor is
// pushed dark, cool and low in contrast here, so every tileset is covered,
// then lit by the light map. Strengths: include/config/LookConfig.h.
const char* batchTileFragmentShader =
    GAMBIT_GLSL_VERSION GAMBIT_GLSL_PRECISION_HIGH
    R"(
in vec2 TexCoord;
in float Shade;  // the terrain's slope light: < 1 on faces turned away
in vec3 Ground;  // ground position in tiles (laid flat), material layer
out vec4 FragColor;

uniform sampler2D image;
uniform mediump sampler2DArray detail;  // one CC0 texture per material
uniform vec3 detailParams;  // on (0/1), tiles per repeat, strength
uniform vec3 waterParams;   // seconds, ripple strength, glint strength
uniform sampler2D lightMap;
uniform float look;         // 0 = tiles as painted, 1 = the look
uniform vec2 viewportSize;  // framebuffer pixels
uniform vec2 viewportOrigin;  // where the picture starts in the window
uniform vec3 floorTint;
uniform vec3 floorValue;    // min, range, saturation
uniform vec3 floorLight;    // range, knee, add
uniform vec3 floorVignette; // amount, start, power

// Ground detail: a photo texture per material, laid flat on the ground in
// world space (not per tile, so it does not repeat every 0.65 m) and
// stored around a mean of 0.5. It modulates the tile's own colour, so the
// palette and the world values below are unchanged on average. A second,
// larger and turned sample breaks up the repeat.
vec3 groundDetail() {
    vec2 g = Ground.xy / detailParams.y;
    float layer = floor(Ground.z + 0.5);
    vec3 a = texture(detail, vec3(g, layer)).rgb;
    vec2 g2 = mat2(0.8, -0.6, 0.6, 0.8) * g * 0.37 + 0.31;
    vec3 b = texture(detail, vec3(g2, layer)).rgb;
    vec3 d = (a * 0.65 + b * 0.35) * 2.0;
    return mix(vec3(1.0), d, detailParams.z);
}

// --- LookStudy (GAMBIT_LOOK): blended ground and marks on it. Study only.
uniform vec3 study;            // floor on, story on, wall (cliff) layer
uniform sampler2D materialMap; // one texel per tile: its material layer
uniform sampler2D wallMap;     // one texel per tile: distance to a wall
uniform sampler2D meanColour;  // one texel per material: its mean colour
uniform sampler2D cultMark;    // the cult's mark: paint coverage
uniform vec2 gridSize;
uniform float gridCentreY;
uniform int markCount;
uniform vec4 markA[40];        // world xy, kind, seed
uniform vec4 markB[40];        // direction, half length, half width
uniform float rooms;           // the rooms study: paving, steps, magma
uniform float openGround;      // the overworld b-roll: banks of water blend too
float zoneOf(vec2 g) {         // the map's Biome code for this tile
    return floor(texelFetch(materialMap, ivec2(clamp(floor(g), vec2(0.0), gridSize - 1.0)), 0).g * 255.0 + 0.5);
}

float hash21(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
float vnoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1, 0)), f.x),
               mix(hash21(i + vec2(0, 1)), hash21(i + vec2(1, 1)), f.x), f.y);
}
float fbm(vec2 p) {
    return vnoise(p) * 0.5 + vnoise(p * 2.03 + 7.1) * 0.3 + vnoise(p * 4.1 + 3.7) * 0.2;
}
float materialAt(vec2 cell, float own) {
    float m = floor(texelFetch(materialMap, ivec2(clamp(cell, vec2(0.0), gridSize - 1.0)), 0).r * 255.0 + 0.5);
    return (m > 200.0 || m == study.z) ? own : m;
}
// Ground colour with materials that grade into each other along a ragged
// line instead of stepping tile by tile. Wall tiles never bleed in.
// `wet` is how much of it is water (detail layers with alpha 0).
vec3 blendedGround(out vec3 det, out float wet) {
    wet = 0.0;
    float own = floor(Ground.z + 0.5);
    vec2 g = Ground.xy;
    vec2 w = vec2(fbm(g * 0.42), fbm(g * 0.42 + 31.7)) - 0.5;
    vec2 p = g + w * 5.0 - 0.5;
    vec2 i = floor(p), f = smoothstep(0.0, 1.0, fract(p));
    vec3 col = vec3(0.0);
    det = vec3(0.0);
    vec2 uvA = g / (detailParams.y * 1.7);
    vec2 uvB = mat2(0.8, -0.6, 0.6, 0.8) * uvA * 0.31 + 0.31;
    for (int k = 0; k < 4; k++) {
        vec2 o = vec2(float(k & 1), float(k >> 1));
        float wt = mix(1.0 - f.x, f.x, o.x) * mix(1.0 - f.y, f.y, o.y);
        float m = materialAt(i + o, own);
        col += wt * texelFetch(meanColour, ivec2(int(m), 0), 0).rgb;
        vec4 near = texture(detail, vec3(uvA, m));
        det += wt * (near.rgb * 1.1 + texture(detail, vec3(uvB, m)).rgb * 0.9);
        wet += wt * step(near.a, 0.5);
    }
    det = mix(vec3(1.0), det, 0.62);
    // Broad worn and dusty patches, so a yard is not one even carpet.
    float broad = fbm(g * 0.055 + 3.0);
    float mid = fbm(g * 0.21 + 11.0);
    col *= mix(0.62, 1.42, smoothstep(0.28, 0.72, broad)) * mix(0.84, 1.16, mid);
    // Ground darkens into the foot of a wall.
    float wall = texture(wallMap, g / gridSize).r * 8.0;
    col *= mix(0.42, 1.0, smoothstep(0.3, 4.5, wall + (mid - 0.5) * 1.5));
    return col;
}
// Laid stone: slabs along the walls' own two directions, some cracked, some
// sunk, worn smooth down the middle of the ways. rgb multiplies the ground.
vec3 paving(vec2 g, float zone) {
    bool vaulted = zone == 2.0 || zone >= 12.0;
    vec2 size = vaulted ? vec2(4.2, 3.4) : vec2(3.1, 2.0);
    vec2 p = g + (vec2(fbm(g * 0.9), fbm(g * 0.9 + 9.0)) - 0.5) * (vaulted ? 0.5 : 0.22);
    float row = floor(p.y / size.y);
    p.x += hash21(vec2(row, 3.0)) * size.x;
    vec2 cell = vec2(floor(p.x / size.x), row);
    vec2 f = fract(p / size) * size;
    float gap = min(min(f.x, size.x - f.x), min(f.y, size.y - f.y));
    float h = hash21(cell), h2 = hash21(cell + 17.0);
    float tone = mix(0.70, 1.24, h);
    if (h2 > 0.93) tone *= 0.5;                       // a slab gone: bare earth
    float joint = smoothstep(0.03, 0.13, gap);
    float lit = (1.0 - smoothstep(0.10, 0.30, min(f.x, f.y))) * joint;
    float dim = (1.0 - smoothstep(0.10, 0.34, min(size.x - f.x, size.y - f.y))) * joint;
    float crack = abs(fbm(g * 0.55 + h * 30.0) - 0.5);
    float cracked = h2 < 0.35 ? smoothstep(0.004, 0.014, crack) : 1.0;
    return vec3(tone * mix(0.22, 1.0, joint) * (1.0 + 0.30 * lit - 0.26 * dim) * mix(0.35, 1.0, cracked));
}
// A flight cut across the way: one tread a tile. `way` says which side is up.
float treads(vec2 g, float way) {
    float s = way < 2.0 ? g.x : g.y;
    float f = fract(s);
    float worn = 0.90 + 0.2 * vnoise(vec2(way < 2.0 ? g.y : g.x, floor(s)) * 1.7);
    // u down and v up drop toward the camera: their risers face us.
    if (way == 1.0 || way == 2.0) {
        float riser = smoothstep(0.60, 0.64, f);
        float nose = smoothstep(0.44, 0.52, f) * (1.0 - riser);
        return worn * mix(1.18 + 0.75 * nose, 0.24, riser);
    }
    float shade = 1.0 - smoothstep(0.0, 0.22, f);
    return worn * (1.12 - 0.62 * shade + 0.45 * smoothstep(0.86, 0.97, f));
}
vec3 magma(vec2 g) {
    float t = waterParams.x * 0.09;
    vec2 q = g * 0.32 + vec2(fbm(g * 0.25 + t), fbm(g * 0.25 - t + 4.0)) * 1.8;
    float crust = fbm(q + vec2(t, -t * 0.6));
    float seam = 1.0 - smoothstep(0.0, 0.085, abs(crust - 0.5));
    vec3 hot = mix(vec3(0.85, 0.16, 0.02), vec3(1.0, 0.72, 0.24), seam);
    return mix(vec3(0.17, 0.035, 0.02), hot, max(seam, smoothstep(0.50, 0.68, crust)));
}
// The lair's floor: ropes of dried slime, wet along their backs.
vec3 slime(vec2 g, out float wet) {
    vec2 q = g * 0.34 + (vec2(fbm(g * 0.3), fbm(g * 0.3 + 5.0)) - 0.5) * 3.2;
    float rope = 1.0 - abs(fbm(q) - 0.5) * 7.0;
    float fine = 1.0 - abs(fbm(q * 2.6 + 3.0) - 0.5) * 7.0;
    float r = max(rope, fine * 0.72);
    wet = smoothstep(0.80, 0.98, r) * smoothstep(0.42, 0.62, fbm(g * 0.8 + 2.0));
    return vec3(mix(0.62, 1.32, smoothstep(0.1, 0.9, r)));
}

// Marks on the ground: rgb multiplies the ground, a adds pale paint/ash.
vec4 groundMarks(out float paint, out float ember) {
    paint = 0.0;
    ember = 0.0;
    vec2 wp = vec2((Ground.x - Ground.y) * 32.0,
                   (Ground.x + Ground.y) * 16.0 - 16.0 - gridCentreY);
    vec3 mul = vec3(1.0);
    float pale = 0.0;
    for (int i = 0; i < markCount; i++) {
        vec4 a = markA[i], b = markB[i];
        vec2 d = (wp - a.xy) * vec2(1.0, 2.0);
        float reach = b.z + b.w * 2.0;
        if (dot(d, d) > reach * reach * 1.6) continue;
        vec2 q = vec2(dot(d, b.xy), dot(d, vec2(-b.y, b.x)));
        float n = fbm(d * 0.012 + a.w);
        float fine = fbm(d * 0.05 + a.w * 1.7);
        if (a.z < 1.5) {            // scorch
            float r = length(d) / b.z + (n - 0.5) * 0.9;
            float k = 1.0 - smoothstep(0.25, 1.0, r);
            mul *= mix(vec3(1.0), vec3(0.30, 0.27, 0.27), k);
            pale += 0.05 * smoothstep(0.75, 0.95, r) * (1.0 - smoothstep(0.95, 1.2, r)) * fine;
        } else if (a.z < 2.5) {     // trench: dug centre, thrown-up banks
            float along = q.x / b.z;
            float width = b.w * mix(0.55, 1.15, along * 0.5 + 0.5);
            float s = (q.y + (n - 0.5) * 60.0) / width;
            float ends = smoothstep(-1.05, -0.7, along) * (1.0 - smoothstep(0.92, 1.05, along));
            float cut = (1.0 - smoothstep(0.55, 0.95, abs(s))) * ends;
            float bank = smoothstep(0.75, 1.05, abs(s)) * (1.0 - smoothstep(1.1, 1.75, abs(s))) * ends;
            float streak = vnoise(vec2(q.x * 0.006, q.y * 0.09));
            mul *= mix(vec3(1.0), vec3(0.34, 0.31, 0.31) * (0.7 + 0.7 * streak), cut);
            mul *= 1.0 + bank * (s > 0.0 ? 0.75 : -0.30) * (0.5 + fine);
        } else if (a.z > 6.5) {     // a channel of fire under a stone grate
            float s = abs(q.y) / b.w;
            float ends = 1.0 - smoothstep(0.985, 1.0, abs(q.x / b.z));
            float bar = smoothstep(0.43, 0.46, abs(fract(q.x / 96.0) - 0.5)) * 0.85;
            s *= 0.80 + 0.75 * fbm(q * 0.021);    // broken, never a ruled line
            float slot = (1.0 - smoothstep(0.42, 0.60, s)) * ends;
            mul *= mix(vec3(1.0), vec3(0.42), (1.0 - smoothstep(1.35, 1.6, s)) * ends);
            ember = max(ember, slot * (1.0 - bar) * (0.66 + 0.25 * sin(q.x * 0.02 - waterParams.x * 1.3)));
        } else if (a.z < 3.5 || a.z > 5.5) {  // drag marks, or claw gouges
            float grooves = a.z < 3.5 ? 2.0 : 4.0;
            float along = q.x / b.z;
            float s = (q.y + (vnoise(vec2(q.x * 0.004 + a.w, 1.0)) - 0.5) * 50.0) / b.w;
            float ends = 1.0 - smoothstep(0.9, 1.0, abs(along));
            float lane = abs(fract((s * 0.5 + 0.5) * grooves) - 0.5) * 2.0;
            float inside = 1.0 - smoothstep(0.98, 1.02, abs(s));
            float line = (1.0 - smoothstep(0.18, 0.5, lane)) * inside * ends;
            line *= 0.45 + 0.55 * smoothstep(0.3, 0.6, fbm(vec2(q.x * 0.012, s * 2.0) + a.w));
            float lipLight = smoothstep(0.5, 0.65, lane) * (1.0 - smoothstep(0.65, 0.95, lane)) * inside * ends;
            mul *= mix(vec3(1.0), vec3(0.36, 0.34, 0.35), line);
            mul *= 1.0 + 0.28 * lipLight * fine;
        } else if (a.z < 4.5) {     // oil
            float r = length(d) / b.z + (n - 0.5) * 1.3;
            float k = 1.0 - smoothstep(0.62, 0.72, r);
            mul *= mix(vec3(1.0), vec3(0.26, 0.28, 0.33), k);
        } else {                    // the cult's mark (Noah's drawing), worn paint
            vec2 u = d / b.z * 0.5 + 0.5;
            if (all(greaterThan(u, vec2(0.0))) && all(lessThan(u, vec2(1.0)))) {
                float worn = smoothstep(0.24, 0.46, fine * 0.55 + n * 0.5);
                paint = max(paint, texture(cultMark, u).r * mix(0.25, 1.0, worn));
            }
        }
    }
    return vec4(mul, pale);
}

// Water (layers with alpha 0 in the detail array): two samples of a
// pattern drift against each other, so the surface moves; where both are
// bright a glint catches the light. Returns the ripple (mean ~1) in x and
// the glint (0..1) in y.
vec2 waterSurface() {
    float t = waterParams.x;
    // Every water layer holds the same pattern (tools/maps/ground_detail.py);
    // on a bank the tile's own layer may be dry, so take the river's.
    float layer = openGround > 0.5 ? 9.0 : floor(Ground.z + 0.5);
    vec2 g = Ground.xy / (detailParams.y * 2.8);
    float a = texture(detail, vec3(g + vec2(0.031, 0.017) * t, layer)).r;
    float b = texture(detail, vec3(g * 1.37 + vec2(-0.023, 0.029) * t + 0.5, layer)).r;
    float r = a * b * 4.0;
    return vec2(1.0 + (r - 1.0) * waterParams.y, smoothstep(1.35, 2.1, r) * waterParams.z);
}

void main() {
    vec4 tile = texture(image, TexCoord);
    // Applied after the world values, so the dark floor's lift (floorValue.x)
    // does not wash the detail out.
    vec3 detailMul = vec3(1.0);
    float glint = 0.0;
    if (detailParams.x > 0.5) {
        bool water = texture(detail, vec3(0.5, 0.5, floor(Ground.z + 0.5))).a < 0.5;
        if (water) {
            vec2 w = waterSurface();
            detailMul = vec3(w.x);
            glint = w.y;
        } else {
            detailMul = groundDetail();
        }
    }
    float lum = dot(tile.rgb, vec3(0.299, 0.587, 0.114));
    vec3 base = mix(vec3(lum), tile.rgb, floorValue.z);
    vec4 marks = vec4(1.0, 1.0, 1.0, 0.0);
    bool wallTile = floor(Ground.z + 0.5) == study.z;
    if (study.x > 0.5 && !wallTile && (glint == 0.0 || openGround > 0.5)) {
        vec3 det;
        float wet;
        vec3 ground = blendedGround(det, wet);
        if (openGround > 0.5) {
            vec2 w = waterSurface();
            det = mix(det, vec3(w.x), wet);
            glint = w.y * wet;
        }
        if (rooms > 0.5) {
            float z = zoneOf(Ground.xy);
            if (z == 3.0 || z == 6.0) {
                float shine;
                ground *= slime(Ground.xy, shine) * (z == 6.0 ? 0.5 : 1.0);
                ground += shine * vec3(0.10, 0.17, 0.13);
            } else if (z >= 8.0) {
                ground *= treads(Ground.xy, mod(z, 4.0));
            } else if (z > 0.0) {
                ground *= paving(Ground.xy, z);
            }
        }
        lum = dot(ground, vec3(0.299, 0.587, 0.114));
        base = mix(vec3(lum), ground, floorValue.z);
        detailMul = det;
    }
    float paint = 0.0;
    float ember = 0.0;
    if (study.y > 0.5 && !wallTile) marks = groundMarks(paint, ember);
    base = (floorValue.x + base * floorValue.y) * floorTint * Shade * detailMul;
    // Dried paint: dark, matte and never glowing, so it is not a telegraph.
    base = mix(base, vec3(0.085, 0.010, 0.013) * (0.6 + 0.4 * detailMul), paint * 0.9);
    base = base * marks.rgb + marks.a * vec3(0.62, 0.58, 0.50);

    vec2 screenUv = (gl_FragCoord.xy - viewportOrigin) / viewportSize;
    vec3 light = texture(lightMap, screenUv).rgb * floorLight.x;
    light = light / (1.0 + light * floorLight.y);
    vec3 lit = base * (1.0 + light) + light * floorLight.z;
    // Glints are light on the water: cool, and brighter where it is lit.
    lit += glint * vec3(0.10, 0.17, 0.24) * (0.35 + light);

    float edge = length((screenUv - 0.5) * 2.0);
    lit *= 1.0 - floorVignette.x *
           pow(clamp(edge - floorVignette.y, 0.0, 1.0), floorVignette.z);

    if (rooms > 0.5) {
        float here = zoneOf(Ground.xy);
        if (here == 5.0) lit = magma(Ground.xy);
        if (here == 0.0) lit = mix(vec3(dot(lit, vec3(0.33))), lit, 0.6) * vec3(0.56, 0.52, 0.50);
        lit = mix(lit, magma(Ground.xy * 1.6) * 1.1 + vec3(0.18, 0.04, 0.0), ember);
    }
    FragColor = vec4(mix(tile.rgb * Shade * detailMul, lit, look), tile.a);
}
)";

TileRenderer::TileRenderer(Camera* camera, SpriteRenderer* spriteRenderer,
                           Texture* whitePixel)
    : camera(camera),
      spriteRenderer(spriteRenderer),
      whitePixel(whitePixel),
      tilesetTexture(nullptr),
      batchBuilt(false),
      verticesUploaded(false),
      vboCapacity(0) {
  initBatchRenderer();
}

TileRenderer::~TileRenderer() {
  glDeleteVertexArrays(1, &VAO);
  glDeleteBuffers(1, &VBO);
  glDeleteProgram(shaderProgram);
  if (detailTexture != 0 && ownsDetail) glDeleteTextures(1, &detailTexture);
}

bool TileRenderer::adoptTextures(const TileRenderer& from) {
  if (!from.tilesetTexture) return false;
  tilesetTexture = from.tilesetTexture;
  detailTexture = from.detailTexture;
  ownsDetail = false;
  return true;
}

void TileRenderer::setRegion(float minX, float maxX, float minY, float maxY) {
  assert(minX < maxX && minY < maxY);
  hasRegion = true;
  regionMinX = minX;
  regionMaxX = maxX;
  regionMinY = minY;
  regionMaxY = maxY;
}

void TileRenderer::prime(const TiledMap& map) {
  if (batchBuilt || !tilesetTexture) return;
  buildTileBatch(map);
  // Without this the ground is drawn tile by tile, and every border between
  // two grounds is a zigzag of tile edges.
  buildStudy(map);
  batchBuilt = true;
}

void TileRenderer::initBatchRenderer() {
  // Create shader program for batched tile rendering
  shaderProgram = OpenGLUtils::createShaderProgram(batchTileVertexShader,
                                                   batchTileFragmentShader);

  // Cache uniform locations
  uniformProjection = glGetUniformLocation(shaderProgram, "projection");
  uniformCameraPos = glGetUniformLocation(shaderProgram, "cameraPos");
  uniformScreenCenter = glGetUniformLocation(shaderProgram, "screenCenter");
  uniformZoom = glGetUniformLocation(shaderProgram, "zoom");
  uniformLook = glGetUniformLocation(shaderProgram, "look");
  uniformViewportSize = glGetUniformLocation(shaderProgram, "viewportSize");
  uniformViewportOrigin = glGetUniformLocation(shaderProgram, "viewportOrigin");
  uniformDetailParams = glGetUniformLocation(shaderProgram, "detailParams");
  uniformWaterParams = glGetUniformLocation(shaderProgram, "waterParams");

  // The look's strengths are compile-time constants: set them once.
  namespace Look = Config::Look;
  glUseProgram(shaderProgram);
  glUniform1i(glGetUniformLocation(shaderProgram, "image"), 0);
  glUniform1i(glGetUniformLocation(shaderProgram, "lightMap"), 1);
  glUniform1i(glGetUniformLocation(shaderProgram, "detail"), 2);
  glUniform3f(uniformDetailParams, 0.0f, 1.0f, 0.0f);
  glUniform3f(glGetUniformLocation(shaderProgram, "floorTint"),
              Look::FLOOR_TINT_R, Look::FLOOR_TINT_G, Look::FLOOR_TINT_B);
  glUniform3f(glGetUniformLocation(shaderProgram, "floorValue"),
              Look::FLOOR_VALUE_MIN * LookStudy::value().floor,
              Look::FLOOR_VALUE_RANGE * LookStudy::value().floor,
              Look::FLOOR_SATURATION);
  glUniform3f(glGetUniformLocation(shaderProgram, "floorLight"),
              Look::LIGHT_RANGE, Look::LIGHT_KNEE, Look::LIGHT_ADD);
  glUniform3f(glGetUniformLocation(shaderProgram, "floorVignette"),
              Look::FLOOR_VIGNETTE, Look::FLOOR_VIGNETTE_START,
              Look::FLOOR_VIGNETTE_POWER);
  glUniform1i(glGetUniformLocation(shaderProgram, "materialMap"), 3);
  glUniform1i(glGetUniformLocation(shaderProgram, "wallMap"), 4);
  glUniform1i(glGetUniformLocation(shaderProgram, "meanColour"), 5);
  glUniform1i(glGetUniformLocation(shaderProgram, "cultMark"), 6);
  glUseProgram(0);

  // Create VAO/VBO for dynamic batched rendering
  glGenVertexArrays(1, &VAO);
  glGenBuffers(1, &VBO);

  glBindBuffer(GL_ARRAY_BUFFER, VBO);
  // Start with zero capacity - will allocate on first render based on actual
  // map size
  vboCapacity = 0;

  glBindVertexArray(VAO);

  // Position attribute
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE,
                        FLOATS_PER_VERTEX * sizeof(float), (void*)0);

  // Texture coord attribute
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE,
                        FLOATS_PER_VERTEX * sizeof(float),
                        (void*)(2 * sizeof(float)));

  // Shade attribute (slope light)
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE,
                        FLOATS_PER_VERTEX * sizeof(float),
                        (void*)(4 * sizeof(float)));

  // Ground attribute: grid position and material layer (ground detail)
  glEnableVertexAttribArray(3);
  glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE,
                        FLOATS_PER_VERTEX * sizeof(float),
                        (void*)(5 * sizeof(float)));

  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindVertexArray(0);

  // Vector will auto-grow in buildTileBatch() based on actual map size
}

void TileRenderer::render(const TiledMap& map,
                          PlayerRenderCallback playerCallback) {
  const auto& tileLayers = map.getTileLayers();
  if (tileLayers.empty()) {
    return;
  }

  // Load tileset if not already loaded
  if (!tilesetTexture) {
    std::string tilesetPath = map.getTilesetImagePath();
    if (!tilesetPath.empty()) {
      tilesetTexture = TextureManager::instance().get(tilesetPath);
      if (!tilesetTexture) {
        Logger::info("Failed to load tileset: " + tilesetPath +
                     ", using placeholder");
        tilesetTexture = whitePixel;
      } else {
        Logger::info("Loaded tileset: " + tilesetPath);
      }
    } else {
      Logger::info("No tileset found in map, using placeholder");
      tilesetTexture = whitePixel;
    }
    loadDetail(tilesetPath);
  }

  // Build all tile vertices into a single batch (only once - tiles are static)
  if (!batchBuilt) {
    buildTileBatch(map);
    buildStudy(map);
    batchBuilt = true;
  }

  liftOrigin = map.terrain().active() ? map.terrain().getOrigin() : 0.0f;
  // Render all tiles in one draw call
  renderBatch();

  // Render all entities on top of tiles
  // Entities are already depth-sorted by RenderSystem before drawing
  // Single callback - no need for multiple depth bands since tiles are drawn
  // first
  playerCallback(0.0f, 1000000.0f);
}

void TileRenderer::buildTileBatch(const TiledMap& map) {
  batchVertices.clear();

  const auto& tileLayers = map.getTileLayers();
  if (tileLayers.empty()) {
    return;
  }

  const tmx::TileLayer* layer = tileLayers[0];
  const TerrainGrid& terrain = map.terrain();
  const auto& tiles = layer->getTiles();

  int tileWidth = map.getTileWidth();
  int tileHeight = map.getTileHeight();
  int columns = map.getTilesetColumns();
  int spacing = map.getTilesetSpacing();

  bool isPlaceholder = (tilesetTexture == whitePixel);

  for (int tileY = 0; tileY < map.getHeight(); ++tileY) {
    for (int tileX = 0; tileX < map.getWidth(); ++tileX) {
      int tileIndex = tileY * map.getWidth() + tileX;
      uint32_t gid = tiles[tileIndex].ID;

      if (gid == 0) continue;  // Skip empty tiles
      // The tileset row is the material (one row per material, its columns
      // are variants), and the ground detail layer with it.
      const float layer = static_cast<float>((gid - 1) / std::max(1, columns));

      float worldX, worldY;
      gridToWorld(map, tileX, tileY, worldX, worldY);
      if (hasRegion && (worldX < regionMinX || worldX > regionMaxX ||
                        worldY < regionMinY || worldY > regionMaxY)) {
        continue;
      }

      // Use world coordinates instead of screen coordinates
      // Camera transformation will be applied in shader
      // For isometric tiles, center the quad at the world position
      float x = worldX - tileWidth / 2.0f;
      float y = worldY - tileHeight / 2.0f;  // Center anchor for proper overlap

      // Calculate UV coordinates for texture atlas
      float u1, v1, u2, v2;
      if (isPlaceholder) {
        u1 = 0.0f;
        v1 = 0.0f;
        u2 = 1.0f;
        v2 = 1.0f;
      } else {
        int tileTextureIndex = gid - 1;
        // FIX: Use actual column count from tileset, not hardcoded 2
        int column = tileTextureIndex % columns;
        int row = tileTextureIndex / columns;
        // Account for spacing between tiles
        int srcX = column * (tileWidth + spacing);
        int srcY = row * (tileHeight + spacing);

        u1 = srcX / (float)tilesetTexture->getWidth();
        v1 = srcY / (float)tilesetTexture->getHeight();
        u2 = (srcX + tileWidth) / (float)tilesetTexture->getWidth();
        v2 = (srcY + tileHeight) / (float)tilesetTexture->getHeight();
      }

      if (terrain.active()) {
        addTerrainTile(terrain, tileX, tileY, worldX, worldY, tileWidth,
                       tileHeight, u1, v1, u2, v2, layer);
        continue;
      }

      // Build 6 vertices (2 triangles) for this tile
      const float gx = static_cast<float>(tileX),
                  gy = static_cast<float>(tileY);
      auto push = [&](float px, float py, float pu, float pv) {
        batchVertices.insert(batchVertices.end(),
                             {px, py, pu, pv, 1.0f, gx, gy, layer});
      };
      // Triangle 1: top-left, bottom-right, bottom-left
      push(x, y + tileHeight, u1, v2);
      push(x + tileWidth, y, u2, v1);
      push(x, y, u1, v1);
      // Triangle 2: top-left, top-right, bottom-right
      push(x, y + tileHeight, u1, v2);
      push(x + tileWidth, y + tileHeight, u2, v2);
      push(x + tileWidth, y, u2, v1);
    }
  }
}

void TileRenderer::addTerrainTile(const TerrainGrid& terrain, int tileX,
                                  int tileY, float worldX, float worldY,
                                  int tileWidth, int tileHeight, float u1,
                                  float v1, float u2, float v2, float layer) {
  // The tile is drawn as its diamond, each corner lifted to the ground's
  // height there: one smooth surface, so slopes and cliffs are the mesh
  // itself. The diamond sits in the middle half of its 64x64 cell.
  const float hw = tileWidth / 2.0f, qh = tileHeight / 4.0f;
  const float um = (u1 + u2) / 2.0f, vm = (v1 + v2) / 2.0f;
  const float vq = (v2 - v1) / 4.0f;
  struct Corner {
    float x, y, u, v;
    int cx, cy;
  };
  const Corner corners[4] = {
      {worldX, worldY - qh, um, vm - vq, tileX, tileY},          // top
      {worldX + hw, worldY, u2, vm, tileX + 1, tileY},           // right
      {worldX, worldY + qh, um, vm + vq, tileX + 1, tileY + 1},  // bottom
      {worldX - hw, worldY, u1, vm, tileX, tileY + 1},           // left
  };
  auto push = [&](const Corner& c) {
    float lift = terrain.cornerLift(c.cx, c.cy);
    batchVertices.insert(
        batchVertices.end(),
        {c.x, c.y - lift, c.u, c.v, slopeShade(terrain, c.cx, c.cy),
         static_cast<float>(c.cx), static_cast<float>(c.cy), layer});
  };
  push(corners[0]);
  push(corners[1]);
  push(corners[2]);
  push(corners[0]);
  push(corners[2]);
  push(corners[3]);
}

float TileRenderer::slopeShade(const TerrainGrid& terrain, int cx, int cy) {
  // Slope light at a corner. Down the screen is +cx and +cy together; to
  // the right is +cx, -cy. A face that drops toward the camera is a cliff
  // seen head on: dark. A face rising to the right is turned to the light
  // (from the upper left): a little brighter.
  auto lift = [&](int x, int y) {
    x = std::clamp(x, 0, terrain.width());
    y = std::clamp(y, 0, terrain.height());
    return terrain.cornerLift(x, y);
  };
  float dcx = (lift(cx + 1, cy) - lift(cx - 1, cy)) * 0.5f;
  float dcy = (lift(cx, cy + 1) - lift(cx, cy - 1)) * 0.5f;
  float down = (dcx + dcy) * 0.5f;   // lift change per step down the screen
  float right = (dcx - dcy) * 0.5f;  // ... per step to the right
  using namespace Config::Look;
  // High ground is a little lighter, low ground darker: plateaus separate
  // into value bands even under the look's dark floor.
  float height = terrain.isDeep() ? 0.0f : TERRAIN_HEIGHT_SHADE * lift(cx, cy);
  float shade = 1.0f + height + TERRAIN_FACE_SHADE * std::min(0.0f, down) +
                TERRAIN_BACK_SHADE * std::max(0.0f, down) +
                TERRAIN_SIDE_SHADE * right;
  return std::clamp(shade, TERRAIN_SHADE_MIN, TERRAIN_SHADE_MAX);
}

void TileRenderer::renderBatch() {
  if (batchVertices.empty()) {
    return;
  }

  // Ensure proper OpenGL state for tile rendering
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  glUseProgram(shaderProgram);

  // Set projection matrix
  glm::mat4 projection =
      glm::ortho(Config::Screen::ORTHO_LEFT, Config::Screen::ORTHO_RIGHT,
                 Config::Screen::ORTHO_BOTTOM, Config::Screen::ORTHO_TOP,
                 Config::Screen::ORTHO_NEAR, Config::Screen::ORTHO_FAR);
  glUniformMatrix4fv(uniformProjection, 1, GL_FALSE, &projection[0][0]);

  // Update camera uniforms every frame
  glUniform2f(uniformCameraPos, camera->x, camera->y - liftOrigin);
  glUniform1f(uniformZoom, camera->zoom);
  glUniform2f(uniformScreenCenter, camera->screenWidth / 2.0f,
              camera->screenHeight / 2.0f);

  // The look: dark floor lit by the light map, when a scene is open.
  bool lookOn = presentation && presentation->sceneOpen();
  glUniform1f(uniformLook, lookOn ? 1.0f : 0.0f);
  glUniform3f(uniformDetailParams, detailTexture != 0 ? 1.0f : 0.0f,
              Config::Look::GROUND_DETAIL_TILES,
              Config::Look::GROUND_DETAIL_STRENGTH);
  glUniform3f(uniformWaterParams, SDL_GetTicks() / 1000.0f,
              Config::Look::WATER_RIPPLE, Config::Look::WATER_GLINT);
  glActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_2D_ARRAY, detailTexture);
  glActiveTexture(GL_TEXTURE0);
  if (presentation) {
    glUniform2f(uniformViewportSize, presentation->targetWidth(),
                presentation->targetHeight());
    glUniform2f(uniformViewportOrigin, 0.0f, 0.0f);  // its own framebuffer
    presentation->bindLightMap(1);
  } else {
    // Straight to the window: the picture may sit inside bars.
    const Letterbox::Rect box = Letterbox::rect();
    const bool known = box.w > 0 && box.h > 0;
    glUniform2f(uniformViewportSize,
                known ? static_cast<float>(box.w)
                      : static_cast<float>(camera->screenWidth),
                known ? static_cast<float>(box.h)
                      : static_cast<float>(camera->screenHeight));
    glUniform2f(uniformViewportOrigin, known ? static_cast<float>(box.x) : 0.0f,
                known ? static_cast<float>(box.y) : 0.0f);
  }

  for (int i = 0; i < 4; i++) {
    glActiveTexture(GL_TEXTURE3 + i);
    glBindTexture(GL_TEXTURE_2D, studyTextures[i]);
  }
  // Bind texture
  glActiveTexture(GL_TEXTURE0);
  tilesetTexture->bind();

  // Upload vertex data only once (tiles are static in world space)
  if (!verticesUploaded) {
    glBindBuffer(GL_ARRAY_BUFFER, VBO);

    size_t requiredCapacity = batchVertices.size();

    // Check if we need to resize the buffer
    if (requiredCapacity > vboCapacity) {
      // Allocate new buffer with actual size needed (not fixed size)
      glBufferData(GL_ARRAY_BUFFER, requiredCapacity * sizeof(float),
                   batchVertices.data(), GL_STATIC_DRAW);
      vboCapacity = requiredCapacity;

      Logger::info(
          "TileRenderer: Allocated GPU buffer for " +
          std::to_string(requiredCapacity / (6 * FLOATS_PER_VERTEX)) +
          " tiles (" +
          std::to_string(requiredCapacity * sizeof(float) / 1024 / 1024) +
          " MB)");
    } else {
      // Buffer is large enough, just update data
      glBufferSubData(GL_ARRAY_BUFFER, 0, requiredCapacity * sizeof(float),
                      batchVertices.data());
    }

    verticesUploaded = true;
  }

  // Draw all tiles in one call
  glBindVertexArray(VAO);
  glDrawArrays(GL_TRIANGLES, 0,
               static_cast<GLsizei>(batchVertices.size() / FLOATS_PER_VERTEX));
  glBindVertexArray(0);

  OpenGLUtils::checkGLError("TileRenderer::renderBatch");
}

void TileRenderer::buildStudy(const TiledMap& map) {
  // LookStudy: what the blended ground needs, once per map.
  // The overworld takes the blend whatever the dungeon's look is, and none
  // of the dungeon's own marks, paving or walls.
  const bool floorOn = openGround || LookStudy::on("floor");
  const bool storyOn = !openGround && LookStudy::on("story");
  const bool roomsOn = !openGround && LookStudy::on("rooms");
  const TerrainGrid& grid = map.terrain();
  if ((!floorOn && !storyOn) || !grid.active()) return;
  const int w = map.getWidth(), h = map.getHeight();
  const int columns = std::max(1, map.getTilesetColumns());
  const auto& tiles = map.getTileLayers()[0]->getTiles();
  std::vector<uint8_t> material(static_cast<size_t>(w * h * 2), 255);
  std::vector<uint8_t> wall(static_cast<size_t>(w * h), 255);
  for (int i = 0; i < w * h; i++) {
    if (tiles[i].ID != 0)
      material[i * 2] = static_cast<uint8_t>((tiles[i].ID - 1) / columns);
    material[i * 2 + 1] = static_cast<uint8_t>(grid.biomeOf(i % w, i / w));
    if (!openGround && grid.blockedTile(i % w, i / w)) wall[i] = 0;
  }
  // Distance to the nearest wall in tiles, up to 8, spread one ring a pass.
  for (int ring = 1; ring <= 8 && !openGround; ring++) {
    std::vector<uint8_t> next = wall;
    for (int y = 1; y < h - 1; y++) {
      for (int x = 1; x < w - 1; x++) {
        const int i = y * w + x;
        if (wall[i] != 255) continue;
        for (int n : {i - 1, i + 1, i - w, i + w, i - w - 1, i + w + 1,
                      i - w + 1, i + w - 1}) {
          if (wall[n] != 255) {
            next[i] = static_cast<uint8_t>(std::min(254, ring * 255 / 8));
            break;
          }
        }
      }
    }
    wall.swap(next);
  }
  // The mean colour of each material's tiles.
  SDL_Surface* raw = IMG_Load(map.getTilesetImagePath().c_str());
  assert(raw && "look study: tileset image");
  SDL_Surface* rgba =
      SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_ABGR8888, 0);
  SDL_FreeSurface(raw);
  const int rowH = map.getTileHeight(), rows = rgba->h / rowH;
  std::vector<uint8_t> mean(static_cast<size_t>(rows * 4), 255);
  for (int r = 0; r < rows; r++) {
    uint64_t sum[3] = {0, 0, 0}, n = 1;
    for (int y = r * rowH; y < (r + 1) * rowH; y++) {
      const uint8_t* px =
          static_cast<const uint8_t*>(rgba->pixels) + y * rgba->pitch;
      for (int x = 0; x < rgba->w; x++, px += 4) {
        if (px[3] < 200) continue;
        for (int c = 0; c < 3; c++) sum[c] += px[c];
        n++;
      }
    }
    for (int c = 0; c < 3; c++)
      mean[r * 4 + c] = static_cast<uint8_t>(sum[c] / n);
  }
  SDL_FreeSurface(rgba);
  auto upload = [](GLuint& id, int tw, int th, GLint inner, GLenum format,
                   const uint8_t* data, GLint filter) {
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, inner, tw, th, 0, format, GL_UNSIGNED_BYTE,
                 data);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
  };
  upload(studyTextures[0], w, h, GL_RG8, GL_RG, material.data(), GL_NEAREST);
  upload(studyTextures[1], w, h, GL_R8, GL_RED, wall.data(), GL_LINEAR);
  upload(studyTextures[2], rows, 1, GL_RGBA8, GL_RGBA, mean.data(), GL_NEAREST);

  SDL_Surface* rawMark = IMG_Load("assets/look_study/cult_mark.png");
  assert(rawMark && "look study: the cult's mark");
  SDL_Surface* mark =
      SDL_ConvertSurfaceFormat(rawMark, SDL_PIXELFORMAT_ABGR8888, 0);
  SDL_FreeSurface(rawMark);
  upload(studyTextures[3], mark->w, mark->h, GL_RGBA8, GL_RGBA,
         static_cast<const uint8_t*>(mark->pixels), GL_LINEAR);
  SDL_FreeSurface(mark);
  glBindTexture(GL_TEXTURE_2D, studyTextures[3]);
  glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                  GL_LINEAR_MIPMAP_LINEAR);
  glBindTexture(GL_TEXTURE_2D, 0);

  constexpr float CLIFF_LAYER = 27.0f;  // generate_planet.py MATERIALS
  const std::vector<LookStudy::Decal> marks =
      openGround ? std::vector<LookStudy::Decal>() : LookStudy::decals();
  assert(marks.size() <= LookStudy::MAX_DECALS);
  glUseProgram(shaderProgram);
  glUniform3f(glGetUniformLocation(shaderProgram, "study"),
              floorOn ? 1.0f : 0.0f, storyOn ? 1.0f : 0.0f,
              openGround ? -1.0f : CLIFF_LAYER);
  glUniform1f(glGetUniformLocation(shaderProgram, "rooms"),
              roomsOn ? 1.0f : 0.0f);
  glUniform1f(glGetUniformLocation(shaderProgram, "openGround"),
              openGround ? 1.0f : 0.0f);
  glUniform2f(glGetUniformLocation(shaderProgram, "gridSize"),
              static_cast<float>(w), static_cast<float>(h));
  float zeroX = 0.0f, zeroY = 0.0f;
  grid.cornerToWorld(0.0f, 0.0f, zeroX, zeroY);
  glUniform1f(glGetUniformLocation(shaderProgram, "gridCentreY"),
              -zeroY - 16.0f);
  glUniform1i(glGetUniformLocation(shaderProgram, "markCount"),
              static_cast<int>(marks.size()));
  for (size_t i = 0; i < marks.size(); i++) {
    const std::string at = "[" + std::to_string(i) + "]";
    glUniform4fv(glGetUniformLocation(shaderProgram, ("markA" + at).c_str()), 1,
                 marks[i].a);
    glUniform4fv(glGetUniformLocation(shaderProgram, ("markB" + at).c_str()), 1,
                 marks[i].b);
  }
  glUseProgram(0);
  Logger::info("LookStudy: blended ground, " + std::to_string(marks.size()) +
               " marks");
}

void TileRenderer::gridToWorld(const TiledMap& map, int tileX, int tileY,
                               float& worldX, float& worldY) {
  // Tiled's isometric grid-to-world formula
  int tileWidth = map.getTileWidth();
  int tileHeight = map.getTileHeight();

  // Calculate position using Tiled's formula
  // Using tileHeight/4 for Y to increase vertical overlap for thick isometric
  // tiles
  worldX = (tileX - tileY) * tileWidth / 2.0f;
  worldY = (tileX + tileY) * tileHeight / 4.0f;

  // Center the map at origin
  // The map's bounding box center needs to be at (0, 0)
  int mapWidth = map.getWidth();
  int mapHeight = map.getHeight();

  // Map center in grid space
  float centerTileX = (mapWidth - 1) / 2.0f;
  float centerTileY = (mapHeight - 1) / 2.0f;

  // Map center in world space (before offset)
  float centerWorldX = (centerTileX - centerTileY) * tileWidth / 2.0f;
  float centerWorldY = (centerTileX + centerTileY) * tileHeight / 4.0f;

  // Offset to center the map at origin
  worldX -= centerWorldX;
  worldY -= centerWorldY;
}

void TileRenderer::loadDetail(const std::string& tilesetPath) {
  // Ground detail lives next to the tileset: "<tileset>_detail.png", one
  // square texture per tileset row (material), stacked top to bottom
  // (tools/maps/ground_detail.py). A map without one draws as before.
  if (tilesetPath.size() < 4) return;
  std::string path =
      tilesetPath.substr(0, tilesetPath.size() - 4) + "_detail.png";
  SDL_Surface* raw = IMG_Load(path.c_str());
  if (!raw) return;
  SDL_Surface* rgba =
      SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_ABGR8888, 0);
  SDL_FreeSurface(raw);
  assert(rgba && "ground detail: could not convert to RGBA");
  const int size = rgba->w;
  assert(size > 0 && rgba->h % size == 0 &&
         "ground detail: layers must be square and stacked vertically");
  assert(rgba->pitch == size * 4);
  const int layers = rgba->h / size;
  glGenTextures(1, &detailTexture);
  glBindTexture(GL_TEXTURE_2D_ARRAY, detailTexture);
  glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, size, size, layers, 0, GL_RGBA,
               GL_UNSIGNED_BYTE, rgba->pixels);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER,
                  GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
  glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
  SDL_FreeSurface(rgba);
  Logger::info("Loaded ground detail: " + path + " (" + std::to_string(layers) +
               " materials)");
}
