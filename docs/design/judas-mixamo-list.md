# Judas: his clips and where they come from

Dec 25, 2026. This replaces the Dec 24 list of Mixamo takes to look for: his
blade is no longer seen in a cut, so the great-sword slashes are not needed.
Every clip is in `tools/sprite_forge/actors/judas.py`, and Noah can change any
key in the pose editor.

| Clip | When it plays | From |
| --- | --- | --- |
| `idle` | Standing | keyed |
| `run` | Running | legs and right arm from `Isaac_slow_run`; left hand set on the sheath |
| `coil`, `stalk` | Charging a technique, still or walking | keyed |
| `draw` | Q, any release, a parry | keyed |
| `sheathe` | The 0.6 s after a full cast; ends on the click | keyed |
| `hilt`, `sheath` | Auto, taking turns | keyed |
| `silence` | R: the Dark Blade drawn, wiped, raised, put away | keyed |
| `unmoved` | Shift+R | keyed |
| `mark` | Shift+E | keyed |
| `hit` | Taking a hit | keyed |
| `death` | Falling | `Isaac_death`, turned to fall away from what he faced |

Shift+D, Drift, has no clip: he glides in the pose he is in.

The game picks charging, sheathing, R and Unmoved from his replicated phase, and
the sheathe and R follow the server's progress through it (`src/ArenaView.cpp`).

Mixamo's Draw Sword 2 was the reference for the reach across to the hilt. Its
left arm holds a shield, so the take itself is not used.
