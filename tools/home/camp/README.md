# The camp (home screen)

The home screen's picture is a set of painted layers in `assets/home/`. The
game (`src/CampScene.cpp`) stacks them, mixes the low-fire and high-fire
paintings so the light flickers, plays the fire's frames and casts each
hero's shadow away from the fire.

## Add or change a hero

You need one picture: the hero **and what they sit on**, transparent
background, no ground, no shadow, any pose.

| Seat | Role | Fire is to their | Light comes from |
|---|---|---|---|
| 1 | Winger | right | picture right |
| 2 | Defender | right | picture right |
| 3 | Striker | left | picture left |
| 4 | Playmaker | left | picture left |

1. `python3 tools/home/camp/add_hero.py <Name> <picture.png>`
   (needs numpy, scipy, pillow).
2. Give the hero a line in `assets/home/heroes.txt`: middle, feet and height
   in a 1920 x 1080 picture, then the dark patch under them.
3. Start the game. A hero without a picture leaves the camp's
   own empty seat, with their name under it.

`<Name>` is the hero's name as the game shows it.

## Add or change a hero's icon

The icon is for the row on the pick screen. Draw it as a square PNG (1024 x
1024) with a transparent background: head and shoulders, eyes about 40% of
the way down, warm light from the left and a blue edge on the right. No frame
or background: the game draws those.

`python3 tools/home/camp/add_icon.py <Name> <picture.png>`

A new hero also needs one line on how they play: `menu.pick.<name>` in
`assets/text/en.txt`, `Pick<Name>` in `include/TextKeys.def`, and a case in
`CampPick::lineFor`.

## Change the camp itself

`build.sh` renders and paints it again (about six minutes on 4 cores).

| File | What it holds |
|---|---|
| `places.py` | Where things stand, shared by every step |
| `scene.py`, `stage.py`, `rig.py` | The 3D camp, its camera and its lights |
| `textures.py`, `horizon.py`, `backdrop.py` | Surfaces, mountains, sky and moon |
| `ink.py`, `style.py`, `paint.py` | The painted look |
| `bake.py` | Writes the layers and the fire's frames to `assets/home/` |

`assets/home/camp.txt` holds the places the game needs (seats, fire, bulbs).
