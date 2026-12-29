#pragma once

// The look: inked heroes on a dark world (docs/design/ART_DIRECTION.md).
//
// Every strength of the presentation layer lives here so the look can be
// tuned in one place. The starting numbers come from the style frame
// (tools/sprite_forge/styleframe.py); where one was changed after looking
// at real frames, the comment says so.
//
// Value is what makes the game read (Clarity): dark world, mid-to-bright
// characters, effects brighter than both.

namespace Config {
namespace Look {

// --------------------------------------------------------------------------
// 1. World values: the floor is dark, cool and low in contrast.
//    floor = (FLOOR_VALUE_MIN + desaturated tile * FLOOR_VALUE_RANGE) * tint
//    Applied in the tile shader, so every tileset is covered.
// --------------------------------------------------------------------------
// Raised from 0.045 / 0.200 (2026-12-12, a human's pick) so the ground
// detail textures read outside the light pools; still well under the heroes.
constexpr float FLOOR_VALUE_MIN = 0.060f;    // black tile texels land here
constexpr float FLOOR_VALUE_RANGE = 0.320f;  // white texels: MIN + RANGE
constexpr float FLOOR_SATURATION = 0.80f;    // how much tile hue survives
constexpr float FLOOR_TINT_R = 0.82f;        // cool slate (style frame)
constexpr float FLOOR_TINT_G = 0.92f;
constexpr float FLOOR_TINT_B = 1.25f;
// Ground detail (TileRenderer, tools/maps/ground_detail.py): a CC0 photo
// texture per material, laid flat across the ground. It modulates the
// tile's colour around 1, so the values above still hold on average.
constexpr float GROUND_DETAIL_TILES = 5.0f;     // tiles per repeat (~2.6 m)
constexpr float GROUND_DETAIL_STRENGTH = 1.0f;  // 0 = flat tiles, 1 = full
// Water (river, lakes, sea, tide pools, bog): moving ripples and glints in
// the tile shader, so water reads as a surface, not a blue floor (Clarity).
constexpr float WATER_RIPPLE = 0.35f;  // how far the ripple moves the value
constexpr float WATER_GLINT = 1.0f;    // glint brightness where ripples meet
// Darkens the floor (only the floor) toward the screen edges.
constexpr float FLOOR_VIGNETTE = 0.40f;
constexpr float FLOOR_VIGNETTE_START = 0.35f;
constexpr float FLOOR_VIGNETTE_POWER = 1.5f;

// Terrain slope light (TileRenderer::slopeShade). Per world pixel the
// ground's lift changes per step down / across the screen.
// A face dropping toward the camera (a cliff seen head on) darkens fast, so
// high ground reads as high at a glance (Clarity).
constexpr float TERRAIN_FACE_SHADE = 0.060f;
// The top of a rise (ground climbing away from the camera) lightens a little.
constexpr float TERRAIN_BACK_SHADE = 0.012f;
// Ground rising to the right faces the light (upper left).
constexpr float TERRAIN_SIDE_SHADE = 0.020f;
// Per world pixel of lift: high ground lighter, low ground darker.
constexpr float TERRAIN_HEIGHT_SHADE = 0.0045f;
constexpr float TERRAIN_SHADE_MIN = 0.22f;
constexpr float TERRAIN_SHADE_MAX = 1.9f;

// --------------------------------------------------------------------------
// 2. Grounding: one fixed key light for every shadow in the game.
//    Must match KEY_LIGHT and CAMERA_ELEVATION_DEG in
//    tools/sprite_forge/forge.py, which lights the baked sprites
//    (x right, y away from the camera, z up).
// --------------------------------------------------------------------------
constexpr float KEY_LIGHT_X = -0.55f;
constexpr float KEY_LIGHT_Y = -0.50f;
constexpr float KEY_LIGHT_Z = 0.68f;
constexpr float CAMERA_COS = 0.8660254f;  // cos(30 degrees)
constexpr float CAMERA_TAN = 0.5773503f;  // tan(30 degrees)
// Where the shadow of a point one sprite pixel above the ground lands,
// in screen pixels: to the right, and up the screen (behind the actor).
constexpr float SHADOW_SHEAR_X = -KEY_LIGHT_X / KEY_LIGHT_Z / CAMERA_COS;
constexpr float SHADOW_SHEAR_Y = KEY_LIGHT_Y / KEY_LIGHT_Z * CAMERA_TAN;
constexpr float CAST_SHADOW_ALPHA = 0.45f;
constexpr float CONTACT_SHADOW_ALPHA = 0.55f;
constexpr float CONTACT_SHADOW_WIDTH = 1.35f;   // times the body radius
constexpr float CONTACT_SHADOW_SQUASH = 0.45f;  // height / width

// --------------------------------------------------------------------------
// 3. Light pools: radial, squashed 2:1 for the isometric floor, summed
//    into a low-resolution light map that the floor shader reads.
//    floor *= 1 + light;  light = sum / (1 + sum * LIGHT_KNEE)
// --------------------------------------------------------------------------
constexpr int LIGHT_MAP_DIVISOR = 4;       // light map is 1/4 resolution
constexpr float LIGHT_RANGE = 8.0f;        // brightest sum the map can hold
constexpr float LIGHT_KNEE = 0.10f;        // crowds of pools roll off
constexpr float LIGHT_ADD = 0.03f;         // a hint of light on black ground
constexpr float LIGHT_POOL_SQUASH = 0.5f;  // 2:1
constexpr int MAX_LIGHT_POOLS = 256;

// A warm pool around every player.
constexpr float PLAYER_POOL_RADIUS = 300.0f;  // world pixels
constexpr float PLAYER_POOL_STRENGTH = 3.2f;
constexpr float PLAYER_POOL_R = 1.00f;
constexpr float PLAYER_POOL_G = 0.62f;
constexpr float PLAYER_POOL_B = 0.32f;
constexpr float HIDDEN_POOL_SCALE = 0.4f;  // stealthed players glow less

// Enemies stand in a faint pool of their genus colour: genus colour arrives
// as light, and a dark body never sits on a dark floor unlit.
constexpr float ENEMY_POOL_RADIUS_SCALE = 3.4f;  // times the body radius
constexpr float ENEMY_POOL_RADIUS_MIN = 60.0f;
constexpr float ENEMY_POOL_STRENGTH = 1.8f;
constexpr float ELITE_POOL_STRENGTH = 2.4f;
// The boss body is dark: it gets the strongest pool so it never sits on an
// unlit floor (Clarity).
constexpr float BOSS_POOL_STRENGTH = 4.5f;
constexpr float BOSS_POOL_RADIUS_SCALE = 1.6f;  // on top of the enemy scale
// While an enemy winds up a hit its pool turns danger red (0 -> this).
constexpr float ENEMY_WINDUP_POOL_STRENGTH = 2.5f;

// Effects light the ground around them; strengths fade with the effect.
constexpr float FX_HIT_STRENGTH = 3.5f;
constexpr float FX_HIT_RADIUS_MIN = 70.0f;
constexpr float FX_BURST_STRENGTH = 3.0f;
constexpr float FX_BURST_RADIUS_SCALE = 1.9f;
constexpr float FX_SWING_STRENGTH = 2.2f;  // slashes and cones
constexpr float FX_RING_STRENGTH = 1.8f;
constexpr float FX_BEAM_STRENGTH = 2.5f;
constexpr float FX_TRAIL_STRENGTH = 1.6f;  // dashes, tethers, lobs, puffs
constexpr float FX_TRAIL_RADIUS = 60.0f;
constexpr float PROJECTILE_POOL_STRENGTH = 2.0f;
constexpr float PROJECTILE_POOL_RADIUS_SCALE = 5.0f;
constexpr float ZONE_POOL_STRENGTH = 1.6f;
constexpr float ZONE_POOL_RADIUS_SCALE = 1.3f;
constexpr float PICKUP_POOL_STRENGTH = 1.2f;
constexpr float PICKUP_POOL_RADIUS = 48.0f;
// Telegraphs brighten as the attack is about to land.
constexpr float TELEGRAPH_POOL_STRENGTH_START = 0.6f;
constexpr float TELEGRAPH_POOL_STRENGTH_END = 1.6f;
constexpr float TELEGRAPH_POOL_RADIUS_SCALE = 1.25f;

// --------------------------------------------------------------------------
// 4. Bloom and grade, applied to the world only (never the HUD).
//    Only pixels drawn as light (effects, telegraphs, auras) bloom;
//    sprites and the floor do not.
// --------------------------------------------------------------------------
constexpr int BLOOM_NEAR_DIVISOR = 4;  // tight glow, 1/4 resolution
constexpr int BLOOM_WIDE_DIVISOR = 8;  // wide glow, 1/8 resolution
constexpr float BLOOM_THRESHOLD = 0.25f;
constexpr float BLOOM_KNEE = 0.25f;
constexpr float BLOOM_GAIN_NEAR = 0.80f;
constexpr float BLOOM_GAIN_WIDE = 0.60f;
// How much of a SpellFx shape's cover counts as light. Below 1 so its hard
// tones keep their edges under the bloom.
constexpr float SPELL_EMISSIVE = 0.72f;
// The spell effects playbook's "stack the glow, warm the edge"
// (artifact 9Re6iuNhrHHsex69hndmrd). The scene is a 16-bit float target, so
// an effect's hot core keeps its brightness above 1 instead of clipping. A
// third, widest glow at 1/16 is fed only by that brightness above 1, so only
// the hottest parts of effects get it and the world keeps its look; its
// light is pushed toward red like film halation. Gains are the lab's.
constexpr int BLOOM_HALO_DIVISOR = 16;
constexpr float BLOOM_GAIN_HALO = 0.34f;
constexpr float HALO_WARMTH = 0.16f;                   // lab: luma * 0.16
constexpr float HALO_WARM_R = 1.0f, HALO_WARM_G = 0.22f, HALO_WARM_B = 0.12f;
// Hotter than white burns toward white (was in SpellFx's shader; with the
// float target it happens here, after the glow has seen the full heat).
constexpr float BURN_FROM = 1.4f;
constexpr float BURN_TO = 4.0f;
constexpr float BURN_AMOUNT = 0.85f;

// The impact frame (playbook lab "Hit-stop, shake, impact frame", the Wade
// mock-up's "one dark frame freezes both silhouettes"): on the biggest hits
// the floor turns one flat colour (the move's core tone x IMPACT_TONE),
// bodies turn to black ink, effects stay lit, and the glow is off. At most
// once per IMPACT_GAP_SECONDS, for IMPACT_SECONDS; "Reduce flashes and shake"
// in Settings turns it off.
constexpr float IMPACT_SECONDS = 0.070f;
constexpr float IMPACT_GAP_SECONDS = 1.0f;
// The lab's 0.35 gave a light, near-white floor in the game (a flash, not
// the mock-up's dark beat); 0.14 keeps it a mid tone the ink reads on.
constexpr float IMPACT_TONE = 0.14f;
// Radial speed lines in the impact frame (the lab's LINES).
constexpr int IMPACT_LINES = 22;
constexpr float IMPACT_INK = 0.006f;  // the bodies' ink, the lab's vec3(.006)
// Reduce flashes and shake: how much screen shake is left.
constexpr float CALM_SHAKE = 0.3f;
// Clarity (playbook "Pillar conflicts"): another player's effects are drawn
// dimmer and thinner than your own, so four casters stay readable. Their
// alpha is multiplied by this.
constexpr float ALLY_FX_ALPHA = 0.6f;
// Bodies covered by an effect are drawn again, faintly, on top of it, so
// you can see who it hit (the playbook's fire breath).
constexpr float COVERED_BODY_ALPHA = 0.45f;
// Grade: soft shoulder, slight gamma lift, a touch more saturation.
constexpr float GRADE_SHOULDER = 0.18f;
constexpr float GRADE_GAIN = 1.12f;
constexpr float GRADE_GAMMA = 0.94f;
constexpr float GRADE_SATURATION = 1.12f;
// A mild vignette over the whole world. Kept weak on purpose: enemies
// coming in from the screen edge must stay readable (Clarity).
constexpr float SCENE_VIGNETTE = 0.12f;

// Colour beyond the map edge (the night sky).
constexpr float VOID_R = 0.03f;
constexpr float VOID_G = 0.03f;
constexpr float VOID_B = 0.06f;

// --------------------------------------------------------------------------
// Live 3D heroes (LiveHero.cpp), from the look lab the user signed off on
// (DECISIONS.md, 2026-12-29 "Live 3D heroes get one splash colour grade").
// --------------------------------------------------------------------------
// Every other number (line width 2.2/1080 of the screen's height x the
// per-part weight x 2, ink, tones, fill, blinds, shadow map, film) is in the
// shaders, copied from the lab word for word; each technique is a switch in
// LiveHeroes::Techniques (F3 panel).
// The splash grade: less colour, a little darker, blues and violets less.
constexpr float LIVE_GRADE_SATURATION = 0.75f;
constexpr float LIVE_GRADE_GAIN = 0.90f;
constexpr float LIVE_GRADE_BLUE_SATURATION = 0.60f;
}  // namespace Look
}  // namespace Config
