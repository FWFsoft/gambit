# Wade: Mixamo animation list

Dec 19, 2026

Wade's kit (`docs/design/wade-kit.md`, PR #294) sends one of 18 forms per
cast (`Arena::WadeForm` in `include/ArenaData.h`). Until now the client
played stand-ins from his first hand-keyed boxing clips, and the stool, the
call, the knockdown and the KO nod had no clip at all
(`src/ArenaView.cpp`, Wade's clip switch). This is the Mixamo set that
replaces them.

## Download settings

Use the same settings for every take:

| Setting | Value |
| --- | --- |
| Format | FBX Binary (.fbx) |
| Skin | Without Skin |
| Frames per second | 30 |
| Keyframe reduction | none |
| In Place | not needed: the bake drops all sideways travel and keeps only the height |

Mirror is off except for `hook_mirror` (below). Save each take as `Wade_<take>.fbx` in a folder outside the repo; only
the retargeted JSON is committed. Retarget each one with:

```bash
<forge python> tools/sprite_forge/mixamo.py wade Wade_<take>.fbx art/models/mocap/Wade_<take>.json
```

## The list

"Take" is the file name, and the JSON's name under `art/models/mocap/`.
"Mixamo search" is what to type in Mixamo's animation search; the exact
title picked is in the last column, as "Title (description)".

| # | Take | Wade's move | Forms it plays | Mixamo search | Picked on Mixamo |
| --- | --- | --- | --- | --- | --- |
| 1 | `jab` | Jab (1), the pawing auto | Jab, Paw | "jab" | Lead Jab (Med Head Jab) |
| 2 | `cross` | Cross (2) | Cross | "cross punch" | Cross Punch (A Cross Punch) |
| 3 | `hook` | Hook (3), both hands | LeadHook, RearHook | "hook punch" | Hook (Mid Hook Punch To The Head); again with Mirror on as `hook_mirror` |
| 4 | `body_jab` | Body jab; mirrored in code (`MIRRORED`), body cross | BodyJab, BodyCross | "body jab" | Lead Jab (Mid Body Jab) |
| 5 | `liver` | Liver shot, a body hook | LiverShot | "body hook" / "body punch" | Hook (Long Hook Punch To The Body) |
| 6 | `uppercut` | Power Shot, The Final Round | Uppercut, FinalRound | "uppercut" | Boxing (Boxing Back Hand Uppercut) |
| 7 | `step` | Footwork step | Step | "boxing step" / "short step" | Medium Step Forward (Medium Boxing Step Forward) |
| 8 | `slip` | Slip, head movement | Slip | "dodge" / "slip" | Dodging (Boxing Dodge Advance) |
| 9 | `guard` | Guard held, rope-a-dope | Guard | "block idle" / "center block" | Center Block (High Center Block) |
| 10 | `knockdown` | Beat the Count: going down | (passive, on the lethal hit) | "knocked down" | Stunned (Male Knocked Down From A Punch) |
| 11 | `get_up` | Beat the Count: up off the canvas | Rise | "getting up" | Getting Up (Getting Up From Being Knocked Down On The Ground) |
| 12 | `sit` | Go to the Corner: onto the stool | Sit, PickCall | "stand to sit" / "sitting" | Stand To Sit (Standing To Sitting Transition) |
| 13 | `ko_nod` | The KO nod | KoNod | "head nod yes" / "nod" | Hard Head Nod (Hard Head Nod Yes): one firm nod |

Notes:

- The hooks: the `hook` take throws with his left (lead) hand and plays
  LeadHook (`hook_L`); the same take downloaded with Mixamo's Mirror box
  ticked throws with the right and plays RearHook (`hook_R`).
- The body cross is the `body_jab` take mirrored by the bake
  (`_mirror`), so it lands with his rear hand. The same maths turns `hook`
  into `hook_mirror`.
- GuardRelease (the counter out of Guard) reuses `cross`.
- Sitting covers the stool and taking a call (PickCall plays while seated).
- The idle is a Mixamo boxing idle (search "boxing idle"), retargeted as
  `Wade_idle.json` and played whole. Run, hit and death are not on this
  list: his current ones stay.

## How the takes are used

`tools/sprite_forge/actors/_wade_mesh.py`, `MOCAP_KIT`, names each clip's
window of its take, frame count and fps. His idle is a Mixamo boxer stance,
so each clip eases in from his idle stance and back out to it (`blend`);
the held states (guard, knockdown, sit) ease in only and hold their last frame. The client (`src/ArenaView.cpp`) plays the
knockdown, the stool and the guard from his kit bits (WADE_DOWN_BIT,
WADE_SITTING_BIT, WADE_GUARD_BIT) for as long as the server holds them.

## Not on Mixamo

Nothing: every move on the list found a take.

- hit: "Head Hit", Receiving A Medium Hit To The Head From A Straight Punch (c9cb57a9-b96c-11e4-a802-0aaa78deedf9)
- death: "Knocked Out", Knocked Out Falling To Back (c9c725f7-b96c-11e4-a802-0aaa78deedf9)
