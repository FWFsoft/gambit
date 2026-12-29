#pragma once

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
};
// The smear his fist leaves. Two calls, around drawing his body: the part
// behind him (front = false), then the part in front.
void punchTrail(SpellFx&, const PunchPose&, bool front);
// A hook's wide swing over everything it hits; the same two parts.
void hookSweep(SpellFx&, const PunchPose&, bool front);
// On whoever was hit, from the moment the fist lands. `size`: 1 for his
// target, less for the rest of the pack.
void punchImpact(SpellFx&, const PunchPose&, float x, float y, float size,
                 float seed);

// Valthor's Hand Below. `grown`: the ritual, 0..1. `age`: since it began.
// `sinceBlow`: since it last struck, or a large number.
void handAtRest(SpellFx&, float x, float y, float grown, float age,
                float sinceBlow);
// It goes down through its own rift and comes up under whoever it hits.
constexpr float HAND_STRIKE_SECONDS = 0.9f;
void handStrike(SpellFx&, float x, float y, float grown, float sinceBlow);

}  // namespace HeroFx
