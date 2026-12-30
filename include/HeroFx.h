#pragma once

#include "ArenaData.h"
#include "PunchFx.h"
#include "SpellFx.h"

// What the heroes' moves look like, built from SpellFx shapes. Every function
// is a pure function of the times it is given; positions are ArenaView's
// layout pixels. How to add a move: docs/design/SPELL_FX.md.
namespace HeroFx {

// Wade, mid punch: what ArenaView knows about the body it is drawing.
struct PunchPose {
  PunchFx::Punch punch;
  float elapsed;               // seconds into the clip, at its own pace
  float sinceContact;          // real seconds since the fist landed
  int frames, fps;             // the clip
  const PunchFx::Cell* cells;  // `frames` of them, for the way he faces
  float feetX, feetY, scale;
  float dirX, dirY;         // where he aimed, in the world
  float reach, arcDegrees;  // what a hook hits
  float size;               // 1, less for the pawing jab
  bool hot = false;         // a counter, or it finished the corner's combo
  bool finalRound = false;  // The Final Round
  bool holding = false;     // stopped dead by the hit right now
  float held = 0.0f;        // seconds he has been stopped so far
  int marks = 0;            // Liver Shot: the Worn Down loading into his fist
  float loadX = 0.0f, loadY = 0.0f;  // Liver Shot: over the target's head, on screen
  float windup = 0.0f;      // seconds from the press to the contact
  // Liver Shot: where each Worn Down pip sits over the target, on screen
  // (pip 0 the first, leftmost); `pips` how many there are.
  float pipX[8] = {}, pipY[8] = {};
  int pips = 0;
};
// The smear his fist leaves. Two calls, around drawing his body: the part
// behind him (front = false), then the part in front.
void punchTrail(SpellFx&, const PunchPose&, bool front);
// The big shape of the punches that have one (the hooks' wide swing over
// everything they hit, the Liver Shot's low dig, the Power Shot's scoop off
// the floor); the same two parts.
void punchSweep(SpellFx&, const PunchPose&, bool front);
// What it does to the floor. Before his body is drawn.
void punchFloor(SpellFx&, const PunchPose&);
// The Liver Shot's wind-up: as he draws his fist back, the Worn Down marks
// leave the target's head one by one and fly into it; he punches them in.
void liverGather(SpellFx&, const PunchPose&);
// How many of the Liver Shot's marks have left the target's head by now.
int liverPulled(const PunchPose&);
// The Liver Shot's blast, where it hit: `x, y` the target's chest on screen,
// `dirX, dirY` the world direction, `reach` and `degrees` the cone it hits
// in, `age` seconds since. It goes out, then fades; it never changes size.
void liverCone(SpellFx&, float x, float y, float dirX, float dirY, float reach,
               float degrees, float age);
// One enemy the Liver cone hit, at its chest on screen: flash, blast, smoke,
// thrown along the cone. `out` how far it stood from the cone's point.
void liverConeHit(SpellFx&, float x, float y, float dirX, float dirY,
                  float out, float age, float seed);
// On whoever was hit, from the moment the fist lands. `size`: 1 for his
// target, less for the rest of the pack.
void punchImpact(SpellFx&, const PunchPose&, float x, float y, float size,
                 float seed);

// The light a blow throws on the floor, `age` seconds after it landed.
struct BlowLight {
  float radius, r, g, b, strength;
};
BlowLight punchLight(uint8_t form, float age, bool holding);

// Wade's other moments, `age` seconds after they happened. Floor: under every
// body. Air: over them.
void wadeMomentFloor(SpellFx&, Arena::WadeMoment, float x, float y, float age);
void wadeMomentAir(SpellFx&, Arena::WadeMoment, float x, float y, float age);
// Mina's moments. `radius` and `heat` are the server's: what is drawn is what
// hits. (fromX, fromY): where it came from, on screen.
struct MinaShot {
  Arena::MinaMoment moment;
  float x, y; // the floor under it, on screen
  float radius, heat;
  float fromX, fromY;
  float age, seed;
  bool primed = false; // it cashes Penalty in: red fire
};
void minaFloor(SpellFx &, const MinaShot &);
void minaAir(SpellFx &, const MinaShot &);
BlowLight minaLight(const MinaShot &);
// The Big One's fuse: how dark the world is, 0..1.
float minaDark(float age);

// Volgore's moments: blood. In the air it is red; what it does to the floor
// is stone and dust, because red on the floor is an enemy's.
struct VolgoreShot {
  Arena::VolgoreMoment moment;
  float x, y;         // his feet, on screen
  float radius, arc;  // the server's reach (pixels) and arc (radians)
  float angle;        // where he aimed, on the ground (Ground::angle)
  float age, seed;
};
void volgoreFloor(SpellFx&, const VolgoreShot&);
void volgoreAir(SpellFx&, const VolgoreShot&);
BlowLight volgoreLight(const VolgoreShot&);
// Seconds since it burst, negative before; and how dark the world is, 0..1.
float volgoreBurst(Arena::VolgoreMoment, float age);
float volgoreDark(float age);
// Blood Price's hook on its way across: where it is from his feet, on screen.
struct RipHead {
  float x, y;
  float u;  // 0 where it starts .. 1 where it ends
};
RipHead ripHead(const VolgoreShot&, float u);
float ripSweep(float age);
// Gore's two hooks (side -1 or 1): in together, then torn apart.
RipHead goreHook(const VolgoreShot&, float age, int side);
// Chain Drag's hooks: how far out they are, 0..1 of the reach.
float dragOut(float age, float radius);
// Into the Red, while it lasts: blood boiling off his back. Before his body.
void volgoreAura(SpellFx&, float x, float y, float now, float strength);

// Letting go of the guard: a wall of air. (dirX, dirY): where, in the world.
void guardRelease(SpellFx&, float x, float y, float dirX, float dirY,
                  float reach, float arcDegrees, float age);

// Wade's lasting states, around drawing his body. `on`: seconds since it
// began; `now`: any steady clock.
struct WadeBody {
  float x, y;                        // his feet
  float dirX, dirY;                  // the way he faces, in the world
  float leadX, leadY, rearX, rearY;  // his fists
  float now;
};
void guardHeld(SpellFx&, const WadeBody&, float on, float sinceHit, bool front);
void counterReady(SpellFx&, const WadeBody&);
void finalRound(SpellFx&, const WadeBody&, bool front);
void spent(SpellFx&, const WadeBody&);
void onTheStool(SpellFx&, const WadeBody&, float on);
void freshLegs(SpellFx&, const WadeBody&, float vx, float vy);
void clinch(SpellFx&, const WadeBody&);

// Valthor's Hand Below. `grown`: the ritual, 0..1. `age`: since it began.
// `sinceBlow`: since it last struck, or a large number.
void handAtRest(SpellFx&, float x, float y, float grown, float age,
                float sinceBlow);
// It goes down through its own rift and comes up under whoever it hits.
constexpr float HAND_STRIKE_SECONDS = 0.9f;
void handStrike(SpellFx&, float x, float y, float grown, float sinceBlow);

}  // namespace HeroFx
