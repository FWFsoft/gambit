# Judas: Mixamo animation list

Dec 24, 2026

The takes for Judas's core buttons (`docs/design/JUDAS_DOSSIER.md`). His kit
runs in the game; his body and these clips do not exist yet.

**Look for:** calm, upright, small movements. Skip anything frantic, held in a
stance pose, or with two swords out. The drawn sword goes back to its sheath
after every cut.

## Download settings

FBX Binary, Without Skin, 30 frames per second, no keyframe reduction. In
Place does not matter for cuts; tick it for the walk and the run. Save each as
`Judas_<take>.fbx` outside the repo. Each one is then retargeted with:

```bash
<forge python> tools/sprite_forge/mixamo.py judas Judas_<take>.fbx art/models/mocap/Judas_<take>.json
```

## The list

The search words are starting points. Nothing has been picked on Mixamo yet,
so the last column is empty.

| # | Take | Judas's move | Mixamo search | Picked |
| --- | --- | --- | --- | --- |
| 1 | `idle` | Standing, hands off the hilts | "standing idle" / "breathing idle" | |
| 2 | `walk` | The calm walk while preparing | "walking" (relaxed, not sneaking) | |
| 3 | `run` | Running | "running" (toes forward) | |
| 4 | `ready` | Preparing: hand on the hilt, held | "draw sword" (its first half) | |
| 5 | `draw_cut` | Q, and the quick release of E | "draw sword" / "sword slash" | |
| 6 | `crescent` | W, Crescent: a wide flat cut | "great sword slash" (horizontal) | |
| 7 | `sever` | F, Sever: one heavy downward cut | "great sword attack" (overhead) | |
| 8 | `pass` | D, Passing Cut: the lunge through | "sword lunge" / "dash attack" | |
| 9 | `sheathe` | The long sheathe, ending on the click | "sheath sword" | |
| 10 | `clean` | R, Moment of Silence: wiping the blade on his sleeve | "wiping" / "brushing" arm | |
| 11 | `hit` | Taking a hit | "hit reaction" | |
| 12 | `death` | Falling | "standing death" | |
| 13 | `parting` | Shift+Q, Parting Heaven: a wide sweep across the front | "great sword slash" (wide, rising) | |
| 14 | `eight` | Shift+W, Eight Directions: a full turn with the blade out | "sword spin" / "spin attack" | |
| 15 | `mark` | Shift+E, Inherit: a small gesture at the enemy | "pointing" / "casting" (one hand) | |
| 16 | `unmoved` | Shift+R, Unmoved: planted, blade up, then one answer | "sword block" + a slash | |
| 17 | `parry` | Shift+F, Still Water: a short turn of the blade | "sword parry" / "sword block" | |

Shift+D, Drift, needs no take: his cloak carries him and the pose he is in
carries on.

`clean` is the one least likely to exist as we want it. If nothing fits, it is
keyed by hand from the end of `draw_cut`.

The auto attack is not designed yet, so it is not on this list.
