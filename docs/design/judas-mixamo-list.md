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

"Found" is what a search on Mixamo turned up on Dec 24. Nothing is downloaded
or watched on his body yet, so these are candidates, not choices.

| # | Take | Judas's move | Mixamo search | Found |
| --- | --- | --- | --- | --- |
| 1 | `idle` | Standing, hands off the hilts | "standing idle" / "breathing idle" | Breathing Idle |
| 2 | `walk` | The calm walk while preparing | "walking" (relaxed, not sneaking) | |
| 3 | `run` | Running | "running" (toes forward) | |
| 4 | `ready` | Preparing: hand on the hilt, held | "draw sword" (its first half) | Withdrawing Sword; Draw Sword 1 and 2 |
| 5 | `draw_cut` | Q, and the quick release of E | "draw sword" / "sword slash" | Stable Sword Outward Slash; Stable Sword Inward Slash |
| 6 | `crescent` | W, Crescent: a wide flat cut | "great sword slash" (horizontal) | Great Sword Slash (five versions) |
| 7 | `sever` | F, Sever: one heavy downward cut | "great sword attack" (overhead) | Great Sword Slash (Downward) |
| 8 | `pass` | D, Passing Cut: the lunge through | "sword lunge" / "dash attack" | nothing under "lunge" |
| 9 | `sheathe` | The long sheathe, ending on the click | "sheath sword" | Sheathing Sword; Sheath Sword 1 and 2 |
| 10 | `clean` | R, Moment of Silence: wiping the blade on his sleeve | "wiping" / "brushing" arm | only Wiping Sweat |
| 11 | `hit` | Taking a hit | "hit reaction" | |
| 12 | `death` | Falling | "standing death" | |
| 13 | `parting` | Shift+Q, Parting Heaven: a wide sweep across the front | "great sword slash" (wide, rising) | |
| 14 | `eight` | Shift+W, Eight Directions: a full turn with the blade out | "sword spin" / "spin attack" | Great Sword High Spin Attack; Standing Melee Attack 360 |
| 15 | `mark` | Shift+E, Inherit: a small gesture at the enemy | "pointing" / "casting" (one hand) | |
| 16 | `unmoved` | Shift+R, Unmoved: planted, blade up, then one answer | "sword block" + a slash | |
| 17 | `parry` | Shift+F, Still Water: a short turn of the blade | "sword parry" / "sword block" | |
| 18 | `hilt` | Auto: a short strike with the hilt | "hilt" | Great Sword Attack (Hilt Melee) |
| 19 | `sheath_hit` | Auto: the same with the sheathed sword | "hilt" / "sheathed" | Sword And Shield Attack (Hilt Melee) |

Shift+D, Drift, needs no take: his cloak carries him and the pose he is in
carries on.

`clean` is the one least likely to exist as we want it. If nothing fits, it is
keyed by hand from the end of `draw_cut`.

The Great Sword Pack and the Pro Sword And Shield Pack hold 51 animations each
in one download, so most of this list may come from two files.
