# Sound effect credits

| Files | Source | Licence |
| --- | --- | --- |
| `hit_*.ogg` | qubodup, "Punch" (https://opengameart.org/content/punch), `qubodupPunch01-05.flac`, downloaded 2026-12-29 | CC0 1.0 |
| `crit_*.ogg`, `hurt_*.ogg` | Kenney, "Impact Sounds" (https://kenney.nl/assets/impact-sounds), as redistributed in the npm package `@netforge/asset-library-files` 0.2.0 (`library/audio/sfx/hit.ogg`, `impact.ogg`, `hurt.ogg`) | CC0 1.0 (public domain; no attribution required) |
| `ability/*.ogg` | Kenney, "Sci-fi Sounds", "RPG Audio", "Impact Sounds" and "Digital Audio" (https://kenney.nl/assets/sci-fi-sounds, /rpg-audio, /impact-sounds, /digital-audio), downloaded from kenney.nl 2026-11-19; each archive's License.txt reads "Creative Commons Zero, CC0". Which clip each file comes from is in `tools/sfx/make_ability_sounds.py`. | CC0 1.0 |

`hit_*.ogg` were converted to mono at -1.5 dBFS peak with ffmpeg; the rest were
converted to mono and levelled by `tools/sfx/make_hit_sounds.py` and
`tools/sfx/make_ability_sounds.py`. Placeholders until the game has its
own sound design.

`help_ping_1.ogg` (the crew's "I need help" call) is synthesised by
`tools/sfx/make_help_ping.sh` from sine tones; it is original to this
project and owes no credit.

`slam_1.ogg` (the Iron Juggernaut's fists in his reveal) is built by
`tools/sfx/make_slam.sh` from tones, noise and one Kenney clip already listed
above (CC0). A placeholder.

`mina/*.ogg` (her Kick, Perfect Kick, the ball on each head, and her blasts)
are built by `tools/sfx/make_mina_ball.sh` from the CC0 `hit_*.ogg` above, sine
tones and noise.
Placeholders.
