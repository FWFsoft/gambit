# Alien Arena prototype: playtest guide

A playable 1 to 4 player prototype of Alien Arena on the Gambit engine.
It exists to answer one question: is this game fun? Everything here is
built to be cheap to change.

![Wade](docs/prototype/wade_combat.gif)
![Suds: fight, infuse, fight](docs/prototype/suds_build_loop.gif)
![El Presidente: grab, carry, slam, hug, throw, splash](docs/prototype/presidente_ingame.gif)

## The loop

1. **Lobby.** Everyone picks a character and locks in. Alone on your own
   machine (Solo, Training) the drop starts once you have picked. On a hosted
   run (`Server --instance`, joined with Direct or `--connect`) it starts by
   itself when four players have locked in, and the lobby says how many are
   still needed. Fewer players need admin mode (below).
2. **Round (3 of them, ~2.5 to 3 min each).** You start at the crashed ship.
   Aliens pour in from all sides; each quarter of the map belongs to one
   genus (north ice, east fire, south poison, west psychic; the minimap
   shows it). Kill things and grab what they drop: **infusions**, and
   **scrap**, the crew's currency. Every kill can drop a little scrap; a
   scrapyard pays a 10-scrap bundle. Carry 10 or more and you are slowed
   until you bank it in the ring around the ship (it starts badly damaged
   and burning; banked scrap patches it and pays for its tiers) or spend
   it: 8 carried scrap repairs a **derelict turret** in a second, and the
   gun goes up on the ship's roof. Raids march on the ship every ~45s.
   There is no zone: go anywhere on the planet. When the timer runs out,
   night falls **where you stand**.
3. **Night (intermission).** Nobody moves. Camped at the ship you heal
   fully, bank any scrap you carried home, can build the ship's next tier
   and open the suit. Camped in the wild you heal part-way (more with
   crewmates within about 50 m), keep your scrap in hand, can't open the
   suit, and something attacks the camp at dawn. A downed player is carried
   into a crewmate's camp, or wakes at the ship if nobody was near. The
   next round starts where you camped. At the ship, open the suit screen. Infusions are items
   (a genus and a body part, like "Venoxarid Talon"); the part gives a
   small stat wherever it goes. Your first infusion becomes your **core**
   ability (E). The rest go into the Offense / Defense / Mobility /
   Genealogy trees, four tiers deep: each slot gives its talent plus the
   infusion's genus effect for that tree (same-genus infusions in a tree
   level it up), and each tier past the first is a choice of one. Drops
   are **Raw** (one dot); drag an infusion onto another of the same genus
   and grade (or press **C**) to combine two into one **Refined** (two
   dots), and two Refined into one **Exalted** (three dots). Tier 3 needs
   Refined, tier 4 Exalted. The first Refined in a tree attunes it to that
   genus; your first Exalted makes you that genus's **Ascendant** for the
   match, and no other genus can be Exalted after that
   (`specs/infusion-grades.md`). Press **R** to ready up.
4. **Final stand.** After round 3 the ship is lost and **The Matriarch**
   arrives. Kill her to win. If the whole crew is down at once, or the ship
   is destroyed during a round, you lose.

Score is per player (damage, healing, kills, revives, objectives, scrap,
minus deaths). The top scorer each round gets a bonus infusion: "when I
win, we win".

## Controls

Two schemes, switched under Esc → Settings → Controls (saved). Nyx still
casts her LMB at the cursor in both schemes; every other hero's LMB is an
auto-attack that locks onto an enemy and repeats until you give another
order.

- **El Presidente:** RMB on an enemy grabs it (a tie-up). Holding a foe,
  RMB another enemy or attack-move to a spot to throw it (Latigo). W is a
  run: hold it to run at the cursor, scooping up the first enemy; let go
  while carrying to throw them ahead. Q is a chop on the enemy under the
  cursor.
- **Kade:** his auto-attack is plant, shoot (a short stun), hop, like
  Kalista: right-click the ground during the wind-up to choose which way
  he hops. RMB on an enemy none of your mirrors reaches (with a charge):
  he leaps in and slams a mirror at its feet first, then shoots the mirror
  into it for a longer stun. RMB on one of your mirrors: the shot carries
  on from it to the nearest enemy (twice your reach). An enemy out of your
  reach that a chain of your mirrors reaches is in range: hovering it
  shows the ricochet, and RMB shoots it through them. Attack-move (A)
  shows where a mirror would go: hold LMB to pin it and turn its glass,
  let go to set it. Charges come back every 12 s.

**Classic (default): click to move**, League of Legends style.

| Input | Action |
| --- | --- |
| RMB | Walk there (around obstacles; hold to steer), or attack the enemy under the cursor (it glows and the cursor becomes a sword). Works on the minimap too |
| A, then LMB | Attack-move: walk there, fighting whatever comes in reach |
| S | Stop |
| LMB | Select an enemy or ally (shows the target plate); ground clears |
| W | Second ability (the old RMB: hold, release to fire) |
| Move before a swing lands | Cancels it (not spent). Moving right after it lands skips the follow-through |

**Modern: WASD**

| Input | Action |
| --- | --- |
| WASD | Move |
| LMB | Auto-attack the enemy under the cursor, the selected one, or the nearest. A swing roots you until it ends |
| RMB | Second ability (hold, release to fire) |

**Both**

| Input | Action |
| --- | --- |
| Tab | Select the next enemy near you |
| Mouse | Aim abilities (they fire at the cursor) |
| Space | Basic attack for heroes without an auto-attack, while the camera is locked |
| Y | Lock / unlock the camera. Locked follows your hero |
| Cursor at a screen edge | Pan the camera (unlocked only) |
| Space (hold) | Bring the camera back to your hero (unlocked only) |
| Q | Special |
| Left Shift | Mobility |
| E | Core ability (needs a core infusion) |
| F | Interact with objectives (scrapyards, turrets) |
| B | Suit screen (only works beside the ship mid-round) |
| I | Pack: a quick look at your infusions and what is installed; hover to read, B opens the suit |
| R | Ready up (night / end screen) |
| U | Upgrade the ship with banked scrap (night only: 30 to dig it out, 50 more to fortify it) |
| O (hold) | Full scoreboard |
| G | "I need help": the whole crew sees an arrow to you, your frame lights up, and a chime plays (once per 3 s) |
| Click a crew frame | Select that crewmate (frames down the left; the target plate shows them) |
| Esc | Pause |
| F3 | Fog of war on / off (for comparing) |

Stand over a downed teammate for 3 seconds to revive them. Standing near
the ship slowly heals you.

**Playtest cheats** (for poking at things, not for real tests):
F1 spawn a Venoxarid Juggernaut where you are aiming (Shift+F1 a Behemoth), F2 stand up both roof turrets (Shift+F2 a Diver where you aim), set the ship burning (60% hull damage)
and bank 80 scrap (enough for both ship tiers),
F5 skip phase, F6 one of every infusion item at every grade, F7 spawn a
pack near you (Shift+F7 a Channeler and its pack where you aim), F8 god mode, F9 kill everything, F10 spawn the boss, F11
spawn a swarm of Toxliths where you are aiming (Shift+F11 a Warden and its prisoners).
F12 opens the effect lab: training allies plus number keys that
poison, amplify, spread, detonate, empower, corrupt and purify (see
`docs/design/EFFECT_VISUALS.md`); Backspace wounds every other crewmate
to 30%, to see the crew frames and the edge arrows.

**Reading the crew** (issue #89): each crewmate has a frame down the left
(portrait, role colour, health, effects; it flashes red on a big hit).
By each hero a red "-n" and green "+n" add up the damage taken and healing
received while a fight lasts and fade 1.5 s after it goes quiet. Isaac's
Blessing is a gold column of light on the blessed ally (and a gold star on
their frame), sparkling when a heal echoes to them; while Lifeline is held
light runs along the bond with a bar for the channel. A crewmate off
screen who is low (40% or less), down, or calling for help gets an arrow
at the screen edge with their health and effects.

## Playable characters

Eight kits are implemented from the Character Concepts doc. Characters
with a green frame on the select screen are playable; the rest are shown
as concept-only.

| Character | Role | In one line |
| --- | --- | --- |
| Suds | Defender | Brews give everyone Guard; lost Guard turns into Wound on enemies; belch stuns enemies and berserks allies |
| Gravon | Striker | Big arcing cleaves, a charged guaranteed crit, a dash; once per round he survives a killing blow as the blade |
| Isaac | Winger | Light cone that heals allies per enemy hit, a Lifeline tether that pulls him in, a blink-heal |
| Zephyr | Playmaker | Piercing wind slashes, a vortex that clusters and stuns, a shield that blows enemies away |
| Mina | Striker | Exploding bomb balls, a charged lob, an artillery barrage |
| Volgore | Defender | Drags enemies in, snares and dooms them, goes Berserk to become a wall |
| Wade | Striker | Three-punch boxing combinations, planted uppercuts while held, Slip to chamber a haymaker counter, a boxing Roll |
| El Presidente | Playmaker | Grappler: grab a foe and carry it overhead, then every button changes: Látigo spin-throw, Bomba leaping sit-out powerbomb, Abrazo bear hug, Grande Rana Bomba belly splash |

Every hit goes through the effects system from the spec (Guard, Wound,
Stunned, Berserk, Vulnerable, and so on), and the 16 infusion effects plus
4 core abilities from the Genera and Infusion spec are all implemented,
along with 28 suit talents (`SUIT_NODES` in `src/ArenaData.cpp`).

## Running it

### Build

Same dependencies as before (see README.md). Then:

```bash
make build
```

### Solo

```bash
./build/Client --embedded
```

### 2 to 4 players on one machine

```bash
./build/Server
```

Then, in separate terminals (one per player):

```bash
./build/Client --connect 127.0.0.1
```

Or the dev script, which starts a server and N clients:

```bash
NUM_CLIENTS=2 make dev
```

### Over a LAN or the internet

The server listens on UDP port 1234. Players connect with:

```bash
./build/Client --connect 192.168.1.20
```

For friends outside your network, forward UDP 1234 to the host or use a
virtual LAN tool (Tailscale, ZeroTier) and connect to that address.

A host can ask for a password. Set `GAMBIT_SERVER_PASSWORD` in the server's
environment, or point `--password-file <path>` at a file with the password on
one line (never a command-line value: process lists show those). A set but
empty password, or a file that cannot be read, stops the server at start. On a
Linux host from `tools/host/setup.sh`, run `tools/host/setup.sh
--set-password`. Players then pick Direct and are asked for it. The password is
never sent or logged, but it only keeps casual visitors out: someone who
records the exchange can guess it offline (slowly), and the game traffic is
not encrypted. Tailscale stays the way to host.

Testers on Windows don't need to build: CI's `windows-build` job makes a
zip of Client.exe and Server.exe with everything they need, and a
one-page guide (`docs/windows/README.txt`: join the Tailscale network,
unzip, run `Client.exe`, save the host's address once in Settings, then
Play, Direct in the lobby).
Everyone must run the same build.

**First launch.** Until `settings.ini` says `tutorial_done=true`, `Client`
with no flags opens on the title and any press plays the crash and drops you
into Instance 0 as Wade with a CPU crew, on a server of its own (it does not
look for one on this machine). Winning that run sets the line, and launches
open on the home screen from then on. To get home sooner: Esc, Leave to Main
Menu. Any flag that says where to go (`--connect`, `--embedded`, `--map`...)
skips all this; the dev scripts pass `--connect 127.0.0.1`. To see it again,
delete the `tutorial_done` line.

**Offline.** With no server running and no network, after the tutorial, start
`Client` with no flags: it looks for a server on this machine for under a second, finds none,
and runs the server inside its own process (an in-memory transport, no port
opened). Play, then Training in the lobby starts a second such client
(`--embedded --training --start-at-heroes`) and closes the first; closing the
window ends the server with the process. Only Direct goes to a real host.
The Tutorial tile stays locked until a tutorial exists.

To make that zip yourself, on a Windows PC with Visual Studio, after
configuring once (`cmake -B build-win -A x64 -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows -DGAMBIT_WITH_GROOT=OFF`),
one line builds the game and writes `dist/AlienArena-windows-<sha>.zip` (client,
server, DLLs, assets, README.txt, VERSION.txt), the same zip CI makes:

```
cmake --build build-win --config Release --target windows-zip
```

macOS and Linux cannot build the Windows client; there the target stops with
a message. Download the zip CI built for the latest main instead (needs the
`gh` CLI, signed in; it lands in `AlienArena-windows-<sha>/`):

```bash
gh run download "$(gh run list --repo FWFsoft/gambit --workflow build.yml --branch main --status success --limit 1 --json databaseId --jq '.[0].databaseId')" --repo FWFsoft/gambit --pattern 'AlienArena-windows-*'
```

To host a co-op run from your own Linux PC, and play on it too, run
`tools/host/coop.sh`, then `tools/host/coop.sh --play`. It needs no root: it
builds main, starts the server and prints the address and the matching Windows
zip. See `tools/host/README.md`.

To host from a Linux box (Debian/Ubuntu) that should always be up for
testers, run `tools/host/setup.sh` once: it builds the server, installs it
as a systemd service that starts on boot and restarts on a crash (running
`./Server --instance`), and prints the address to give testers. Running it
again updates; see `tools/host/README.md` for update, stop, logs and
uninstall.

#### Admin mode: start a hosted run with 1 to 3 players

For the team's own runs (Noah, Matt), not for testers. On a hosted run
the lobby only starts at four humans. With admin mode on, the lobby of that
client shows **Start run** once you have locked in a hero, and CPU heroes
take the empty roles. Turn it on for a client in either way:

- add a line `admin=true` to that client's `settings.ini` (next to
  `Client.exe`; there is no menu for it, and the game keeps the line when it
  saves settings), or
- start it with `--admin`: `./build/Client --connect 192.168.1.20 --admin`.

Any admin client can start, whether or not it is the host (the host is just
whoever joined first). It must have locked in a hero itself. It is a
convenience switch, not a permission system: the client tells the server it is
an admin and the server believes it. Solo with AI, Training and the sim do not
need it and ignore it. Never commit `settings.ini`.

The map and mode are the server's to choose: start it with `--instance`
(or `--training`, `--map <path>`), and each client loads whatever the
server hosts when it joins, whatever flags the client was given. A client
that was set for another map says so in its log ("The server hosts ...:
loading the server's map").

A hosted server refuses the debug keys (skip phase, god mode, spawns, free
infusions) from clients and says so once per player in its log. To allow
them, for your own testing, start it with `--allow-debug`, as the local dev
scripts do. Solo with AI and Training are not hosted and keep them.

## What is real and what is placeholder

- **Characters:** Wade, El Presidente, Suds and Gravon are built by the sprite forge
  (`tools/sprite_forge`, see its README): 3D models in code, rendered to
  8-direction pixel art with real animation frames for every move. The
  other four are still a single pose cut from their concept art, mirrored,
  with procedural animation (bob, lean, lunge, squash, hit flash) until
  they get a forge actor. New art follows the silhouette rules in
  `docs/design/ART_DIRECTION.md`.
- **Enemies:** Toxlith is a forge actor; the rest are the alien-arena sprite sheets (idle / run / die),
  with the per-genus stats from the Unity project. The boss reuses the
  Synaptogon body, tinted.
- **Map:** generated by `tools/arena_map/generate_arena.py`. Flat,
  low-contrast tiles on purpose so combat reads clearly. It is a normal
  Tiled file: open `assets/maps/arena.tmx` in Tiled to move things.
- **Ship:** the existing placeholder sprite.
- **Effects:** drawn in code (arcs, cones, bursts, beams), coloured by
  theme. Suds' can and the explosion use the sheets from alien-arena.
- **Audio:** none yet beyond the existing music system.

## Tuning

Numbers live in two places:

- `src/ArenaData.cpp`: enemy stats, character health / speed, cooldowns
  and ability text
- `include/ArenaData.h` (`Arena::Tuning`): round length, zone sizes,
  enemy pressure, ship health, revive time, scoring

Ability behaviour is in `src/CharacterKits.cpp` (one class per character),
infusions in `src/Infusions.cpp`, enemy behaviour in `src/EnemySystem.cpp`,
match flow in `src/MatchDirector.cpp`.

Before playtesting a balance change, run the bot simulator. It plays a
whole match on the real server code in under a second:

```bash
./build/ArenaSim --bots Suds,Gravon,Isaac,Zephyr
./build/ArenaSim --bots Wade --seed 3
```

Current balance with the simple bots (3 seeds each): Suds + Gravon +
Isaac + Zephyr won 2 of 3; Mina + Volgore + Wade + Isaac lost all 3,
once in the boss fight; 2-player teams fell in rounds 1 to 3; solo always
fell in round 1. The bots never dodge telegraphs and never use the suit
mid-round, so people should do clearly better. If solo or duo still
feels hopeless with humans, lower `ENEMIES_BASE` in `Arena::Tuning`
first.

### The CPU crew brain

CPU crewmates run on the crew brain (`include/CrewBrain.h`): a Recast
navmesh and crowd for walking, a coordinator behaviour tree
(`assets/ai/crew/crew.xml`) for travel, tank-led pulls and posts in a fight,
and rotation trees per hero (`assets/ai/crew/<Name>.xml`; Volgore and Mina
so far). Edit a tree and restart; no rebuild. To compare with the old bots,
start a solo game with `./build/Client --embedded --classic-crew`.

```bash
# Old rules vs brain on waiting camps (all-CPU crew), with crew metrics:
./build/ArenaSim --pack 8 --camp --bots Volgore,Isaac,Mina,Zephyr --quiet
./build/ArenaSim --pack 8 --camp --bots Volgore,Isaac,Mina,Zephyr --quiet --brain
# One bot stands in for you; the rest follow it as CPUs:
./build/ArenaSim --pack 8 --bots Volgore,Isaac,Mina,Zephyr --human Zephyr --brain
# Top-down pictures (navmesh, spots, who each enemy faces) of the first pulls:
./build/ArenaSim --pack 2 --camp --bots Volgore,Isaac,Mina,Zephyr --brain --snapshot /tmp/crew
```

The tank leads the crew, you included: a CPU tank picks the next
objective (turrets first), pulls its guards, and one CPU works it while the
rest cover. If you start an objective yourself, the crew comes to cover
you. Full matches print an `objectives completed` line, by type:

```bash
./build/ArenaSim --bots Volgore,Isaac,Mina,Zephyr --quiet --brain
```

`GAMBIT_GROOT=1` publishes each tree live to Groot2 (ports from 1667, two
apart), so you can watch a bot decide. `GAMBIT_SIM_DEBUG=1` prints who
opened each trial pull.

## What to look for in a playtest

The design pillars (full text in `docs/design/PILLARS.md`), phrased as
questions. Design decisions made so far, and which ones still need a
human review, are in `docs/design/DECISIONS.md`.

- **Strategic crunch:** does the shrinking zone force real decisions
  (one more fight vs. head back)? Is round 1 too long or too short?
- **Comradery in competition:** do people help each other (revives,
  Isaac / Suds buffs) while still caring about the scoreboard?
- **Creative builds:** do infusion choices feel different? Does anyone
  build around Suds' Guard / Wound loop or Gravon's crits? With grades:
  does upgrading still feel too fast? Does anyone combine, and is wide vs
  deep a real choice? Does anyone ascend by the boss?
- **Clarity:** can you read enemy attacks (red telegraphs) and dodge them?
  Is it obvious which hits are yours?

Useful things to note: which character people pick first and which they
avoid, when people die and why, and whether anyone ever opens the suit
screen mid-round.
