# The camp (home screen)

The home screen's picture is made by the game as it runs (`src/CampScene.cpp`)
from drawings in `assets/home/` **with no light painted on them**. The game
lights them from the moon and the fire, casts every shadow, and puts one film
finish over the whole picture. The menu is drawn on top, without the finish.

Places are in a 1920 x 1080 scene. The tools need `numpy` and `opencv-python`.

## Add or change a hero

| You need | Then run |
|---|---|
| Them **and what they sit on**: transparent background, no ground, no shadow, no light | `add_hero.py <Name> seat.png --x 1714 --feet 936 --tall 384` |
| Their icon: square, head and shoulders | `add_icon.py <Name> icon.png Playmaker` |
| Their splash (Heroes page) | `add_splash.py <Name> splash.png --across 40 --down 50` |

`<Name>` is the hero's name as the game shows it. `add_hero.py` evens out the
ink, makes the normal map (which way each part faces), finds where they touch
the ground, and writes their entry in `assets/home/heroes.txt`.

Look at the result without the menu, at one moment, with any crew:

`GAMBIT_CAMP="Isaac,Volgore,Wade,<Name>@2.4" ./build/Client --embedded --instance`

A hero without a picture leaves the empty seat, with their name under it.

### The lines of an entry

| Line | What it is |
|---|---|
| `at x y` | the picture's middle and lowest point |
| `size w h` | how large it is in the scene |
| `thick n` | how deep they are on the ground, front to back: 30 for someone sitting, 9 for someone leaning on a wall |
| `ground ...` | how far down the picture it meets the ground, at 49 places from left to right. Shadows start here; made by the tool |
| `leaning` | against the RV: in its shade, with a shadow right behind |
| `glow x y size wide  r g b` | a lamp of their own in the picture (Isaac's lantern, MILES' goggles) |
| `floor x y  r g b` | the light that lamp throws on the ground |

The seats, left to right: Winger, Defender, Striker, Playmaker. Two heroes of
one role share a spot, since only one of them sits there at a time.

A new hero also needs one line on how they play: `menu.pick.<name>` in
`assets/text/en.txt`, `Pick<Name>` in `include/TextKeys.def`, and a case in
`CampPick::lineFor`.

## Change the camp itself

`assets/home/camp.txt` holds the fire, the RV, the seats, the props (the same
lines as a hero), the bulbs and the painted stones that cast shadows. The
light, the shadows and the finish are shaders in `src/CampScene.cpp`.

`rv_parts.jpg` says what each part of the RV is: red the roof, green the
engines, blue the lit windows.
