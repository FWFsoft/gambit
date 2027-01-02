# Gambit Game Engine - Claude Code Guide

## Overview

Gambit is a C++ game engine designed for building 2D isometric ARPG games with a focus on debuggability, stability, and performance. The engine follows a "high-code" philosophy, prioritizing APIs over UIs and developer understanding over hand-holding abstractions.

## Game Design Pillars (read before any gameplay decision)

Gambit is the engine for **Alien Arena**. Every gameplay, balance, UI,
content or art decision, however small, must be made with the four design
pillars in mind. The full text, with how to apply each pillar, is in
`docs/design/PILLARS.md`. Read it before designing or tuning anything.

1. **Strategic Crunch**: you don't have unlimited time, so you must choose
   between valuable options. Ask "with 30 s, what would I skip?" and make
   the skippable thing more valuable. Walk time, pack spacing and kill
   speed are *not* crunch: don't cluster content to save walking, and
   don't tune timing or difficulty yet.
2. **Comradery in Competition**: push each other, never deny each other's
   fun. Reward individual performance in ways that help the team: "When I
   win, we win."
3. **Creative Builds & Dynamic Play**: systems should combine and
   synergise, with no single dominant build, and no two runs alike.
4. **Clarity (Feedback and Recognition)**: game state is readable at a
   glance, every hit has feedback, and dangerous attacks are telegraphed.

Rules for agents:

- **Log decisions.** Any change to how the game plays, looks or feels
  gets an entry in `docs/design/DECISIONS.md`: what was decided, which
  pillars it serves or trades against, and why. Use status "Built, needs
  review". Humans review this log instead of every diff.
- **Name the pillar.** When you choose between options, say which pillar
  decided it, in the log entry and in your summary to the user.
- **Flag conflicts; don't hide them.** If a request, a shortcut or a
  prototype simplification works against a pillar or a design doc, still
  do what was asked, but say so to the user and in the log.
- **Ask before big trade-offs.** If a choice significantly weakens a pillar
  and is hard to undo, ask a human first.
- **Self-check.** Before finishing gameplay work, run the `/design-review`
  skill on your change.
- **Abilities and heroes follow the `/hero-playbook`.** Fantasy, animation,
  effects and sound, a feel review the human plays, kit fit, CPU pilot, then
  sims and balance, in that order. Balance is a check-in before merge, not a
  fix order.

## What the human tunes in a tester ships exactly as tuned (most important rule)

We tune the game in small, isolated testers (Claude artifacts, labs, mock-ups)
because the whole game is too big to tune fine details in. A tester is only
worth the human's time if **what they tune there is what the game does**.
A port that drifts wastes their work, and they may not catch it: on a bad
day they will trust that it went in. So:

1. **The tester must look and act like the game before anyone tunes in it.**
   Use the game's real art, renderer output, effects, timings and input rules
   (frames recorded from the engine, the engine's own numbers). If a simple
   tester came first, make an interim step that brings it to the game's look
   before the human tunes more, and say plainly what still differs.
2. **One source of numbers.** Every value the tester exposes (timings,
   buffers, hitstop, shake, sound layers, volumes) is read from, or written
   to, the same file the game reads (`include/config/*.h` or a data file),
   and a test fails if the tester's values and the game's differ.
3. **Prove the port before saying it's in.** After porting, record the same
   moment in the real game (the client's `--test-mode --record`) and put the
   recording next to the tester's in one artifact, so the human can compare
   them in seconds. Check it yourself first; list every difference you know of.
   Never report "it's in the game" from code alone.
   **When the human is there, lean on them:** launch your best effort in front
   of them and ask "does this work?" rather than recording and checking it
   yourself first. Keep the recorded proof for when they're away or ask.

## How this project remembers

When the human says "remember this", put it where the next agent will meet
it, and tell them where it went:

- **A way of doing a kind of work** (making an ability, tuning a hero,
  making a sprite): the play it belongs to, in a skill (`/hero-playbook`,
  `/ability-fx`, `/character-art`, `/character-tuning`). Skills load when the
  work comes up, so this is the default home.
- **A rule for every session**: this file. Keep it short.
- **A rule the code can enforce**: the code or a test (a config that follows
  the animation, an assert), not a comment.
- **Reference and research**: `docs/design/`, linked from the skill that
  needs it.

Precedence, so old notes don't lock the game in:

1. What the human says in this conversation beats every file.
2. Skills, this file and the design docs beat the decision log.
3. `docs/design/DECISIONS.md` is a log of what was done, not law. Only an
   entry marked **Accepted** by a human is a decision; "Built, needs review"
   and "Proposed" entries are an agent's record and can be changed freely.
   Even an Accepted entry yields to the human's newer word. If a file
   contradicts what the human is asking for, say so and update the file.

## Setting and Tone (read before any story, copy, map or art work)

Read `docs/design/SETTING.md` before you write or design anything a player
sees. The short version:

- **Tone:** an 80s action movie in a cyberpunk-adjacent galaxy. Cocky,
  optimistic heroes; personal stakes; street-brawl combat; dark humour from a
  crew that misreads who the bad guys are.
- **Premise:** ex-Vultures of the Talon Assembly defy orders, enter a Blue
  Zone (Sector 9) and crash on the Umbra Coalition's home planet.
- **Instance 0:** the ship crashes into an underground Venoxarid cult. Story:
  `docs/design/INSTANCE0_NARRATIVE.md`.
- **Don't invent canon.** Mark new names and plot points *(proposed)* until a
  human accepts them.

## In-Game Art (read before making or changing any sprite)

The look and the rules are in `docs/design/ART_DIRECTION.md`. The short
version:

- **The look:** inked heroes on a dark world. The world is dark and
  quiet, characters are the brightest things on screen with solid ink
  shadows, effects are glowing light.
- **The drawing comes from the concept art, not from code.** A character's
  body is an image-to-3D model in `art/models/<Name>.glb`, generated from
  the splash art and turnaround (`art/models/README.md`). Do not model
  bodies from primitives in code; that was tried and failed. You cannot
  generate images. You can turn concept art into a model with
  `tools/sprite_forge/meshy.py`, under the rule below.
- **Meshy credits are the team's money. Ask before every spend.** Before
  any Meshy command that costs credits (`meshy.py generate` or `remesh`,
  or any other paid Meshy API call), run it without `--approve-credits`,
  tell the user the cost, the balance and what they get, and wait for a
  yes to that cost in this conversation. One yes covers one run. Never
  loop or retry a paid command on your own, and use the free route when
  there is one (`fetch`, `shrink.py`). Full rules:
  `art/models/README.md`, "Spending credits".
- **Code does motion, ink, light and consistency.** The sprite forge
  (`tools/sprite_forge/`) fits the model to a skeleton, animates it and
  bakes the sheets. Follow the `/character-art` skill.
- **Look at what you make.** Render previews and read the images before
  claiming anything about how art looks.
- **Maps and scenery** come from a generator, not hand painting:
  `docs/design/MAP_PIPELINE.md` (asset slots for props, landmarks and
  objective set pieces; regenerate with `tools/maps/generate_planet.py`).

## Responding to Gameplay Feedback (Game Feel)

When someone says how an action feels in play ("Volgore Q feels floaty",
"hits feel soft", "it eats my keys"), or asks to make a hero, ability,
animation or combat system feel better, follow the `/combat-feel` skill.
Agents without skills read `.claude/skills/combat-feel/Combat-Feel.md`.
It finds the likely cause among competing ones before changing anything
and saves a case in `docs/design/feel-cases/`. The fix itself follows the
`/hero-playbook` (effects through `/ability-fx`); numbers and balance go to
`/character-tuning`.

## Project Architecture

### Core Design Principles

- **Tiger Style Development**: Assert on negative space, crashing early to catch bugs
- **Fast Build/Boot/Load**: Optimized for rapid iteration cycles
- **Event-Based Architecture**: Games built on the engine operate over asynchronous events rather than traditional update/render loops
- **Fixed 60 FPS**: Update loop always fires, render loop drops frames that aren't ready in 16ms

### Current Implementation Status

The engine is in early development with the following components:

- **Networking**: Client-Server architecture using ENet for P2P networking
- **Window Management**: SDL2-based window system with OpenGL rendering
- **Logging**: spdlog-based logging infrastructure
- **File System**: Basic file system utilities

### Technology Stack

- **Language**: C++17
- **Build System**: CMake
- **Graphics**: SDL2 + OpenGL
- **Networking**: ENet (with planned Steamworks integration for lobbying)
- **Logging**: spdlog

### Project Structure

```
gambit/
├── .claude/
│   └── skills/             # Claude Code skills (SKILL.md format)
│       ├── ability-fx/     # Ability effects: look, timing, recording
│       ├── build/          # Build the project
│       ├── character-art/  # In-game sprites from generated 3D models
│       ├── clean/          # Clean build artifacts
│       ├── dev/            # Development environment (1 server + 4 clients)
│       ├── headless-test/  # Run headless client for automated testing
│       ├── pre-commit/     # Run pre-commit hooks (clang-format, clang-tidy)
│       ├── run-client/     # Run a single client
│       ├── run-server/     # Run the server
│       ├── search/         # Advanced code search tool
│       └── test/           # Run tests
├── CMakeLists.txt          # CMake build configuration
├── CLAUDE.md               # This file - comprehensive guide for Claude
├── DESIGN.md               # Detailed design requirements and decisions
├── README.md               # User-facing documentation
├── include/                # Public header files
│   ├── FileSystem.h
│   ├── Logger.h
│   ├── NetworkClient.h
│   ├── NetworkServer.h
│   └── Window.h
├── src/                    # Implementation files
│   ├── client_main.cpp     # Client executable entry point
│   ├── server_main.cpp     # Server executable entry point
│   ├── FileSystem.cpp
│   ├── Logger.cpp
│   ├── NetworkClient.cpp
│   ├── NetworkServer.cpp
│   └── Window.cpp
└── build/                  # Build output directory (generated)
```

## Dependencies

### Required

- **CMake** (>= 3.16)
- **SDL2**: Graphics and window management
- **ENet**: UDP networking library
- **spdlog**: Fast C++ logging library

### Installation

**macOS (via Homebrew)**:
```bash
brew install cmake sdl2 enet spdlog libsodium
```

**Linux (Ubuntu/Debian)**:
```bash
sudo apt-get install cmake libsdl2-dev libenet-dev libspdlog-dev libsodium-dev
```

## Building the Project

### Manual Build

```bash
mkdir -p build
cd build
cmake ..
make
```

### Using Claude Skills

```bash
# Build the project
/build

# Clean build artifacts
/clean
```

The build process creates two executables:
- `build/Server`: The game server
- `build/Client`: The game client

### WebAssembly Build

To build for the browser (requires Emscripten SDK):

```bash
# Install Emscripten first (see README.md for details)
mkdir -p build-wasm && cd build-wasm
emcmake cmake ..
make
```

This creates `WasmClient.html`, `.js`, `.wasm`, and `.data` files. Serve with:
```bash
python3 -m http.server 8080
# Open http://localhost:8080/WasmClient.html
```

## Running the Project

### Server

Start the game server:
```bash
./build/Server
```

The server listens on `0.0.0.0:1234` for client connections.

### Client

Start a game client:
```bash
./build/Client
```

Clients connect to `127.0.0.1:1234` by default.

### Using Claude Skills

```bash
# Run server only
/run-server

# Run a single client
/run-client

# Run full dev environment (1 server + 4 clients)
/dev
```

## Development Workflow

### Available Skills

The project includes several Claude Code skills for common development tasks:

- **`/build`**: Build the project (Server and Client executables)
- **`/clean`**: Remove build artifacts for a fresh rebuild
- **`/test`**: Run all tests for the game engine
- **`/dev`**: Full development environment (1 server + 4 clients)
- **`/run-server`**: Start the game server on 0.0.0.0:1234
- **`/run-client`**: Start a single client connecting to 127.0.0.1:1234
- **`/headless-test`**: Run headless client for automated testing and verification
- **`/pre-commit`**: Run pre-commit hooks (clang-format, clang-tidy) on all files
- **`/design-review`**: Check a gameplay change against the design pillars and log the decision
- **`/ability-fx`**: Design, build, time and record an ability's visual effect so it lands as hard as Wade's and matches the other heroes
- **`/character-art`**: Make or upgrade a character's in-game sprite from a generated 3D model with the sprite forge
- **`/hero-playbook`**: The order of work for any ability or hero: fantasy, animation, effects and sound, a feel review, kit fit, CPU pilot, sims, balance
- **`/combat-feel`**: Diagnose loose feedback on how an existing action feels ("floaty", "soft", "eats my keys") and find the cause before changing anything
- **`/character-tuning`**: Tune or rebalance a hero's kit or CPU pilot: instance-sim batches before and after (`tools/sim_charts/compare.py`), then the typical run published as a Claude artifact with the chart viewer and ability timeline
- **`/search <symbol>`**: Advanced code search - finds definitions and usages across code, tests, examples, and benchmarks

### Full Development Environment

The `/dev` skill (or `./dev` script) provides a complete local development environment:
1. Builds the project
2. Starts 1 server instance
3. Starts 4 client instances (with 1-second delays between each)
4. Waits for Enter key to terminate all processes gracefully

This simulates a multiplayer environment for testing 4-player co-op gameplay.

### Quick Iteration

For rapid iteration during development:
1. Make code changes
2. Run `/build` to rebuild
3. Run `/run-server` or `/run-client` as needed
4. The fast build/boot cycle enables quick testing without save-states

### Code Search

The `/search` skill provides intelligent code search across the entire codebase:

```bash
# Find a class and all its usages
/search Window

# Find a function/method
/search pollEvents

# Find any symbol
/search NetworkClient
```

The search tool:
- Finds definitions (classes, functions, structs, etc.)
- Locates all usages across code, tests, examples, benchmarks, and fuzz tests
- Shows context (file path, line number, and the actual line)
- Groups results by category for easy navigation
- More powerful than grep - understands C++ code structure

You can also run it directly:
```bash
uv run python .claude/skills/search/search.py <symbol>
```

## Testing

The engine has a comprehensive test suite with 13 test executables covering core systems.

### Running Tests

Run all unit tests:
```bash
make test
# or
/test
```

This runs 12 unit tests covering:
- PlayerMovement, NetworkProtocol, EventBus, InputSystem
- RemotePlayerInterpolation, ClientPrediction, CollisionSystem
- MusicZone, MusicSystem, AnimationController, AnimationSystem, GameLoop

### Balance sim (ArenaSim)

`ArenaSim` (tests/arena_sim.cpp) runs the real server with CPU crews at many
times real time. **By default it measures the mode the team plays**: the
instance run (Instance 0, `assets/maps/instance0_rooms.tmx`) with the roster of
four (Volgore, Isaac, Mina, Zephyr) on the crew brain (`assets/ai/crew/*.xml`),
with permadeath. A run is won when the boss falls and nobody wiped.

```bash
./build/ArenaSim --seed 1 --seeds 20 --metrics out.json   # ~30 s of CPU per seed (the whole route)
# the baseline: --seed 1, 101, 201, 301, each with --seeds 20
./build/ArenaSim --seed 3                                 # one run, full report
./build/ArenaSim --legacy-arena --seeds 20                # the old arena match
```

`--seeds N` prints a headline (wins, pulls cleared, wipes by step, seconds
per pull, deaths, battle rezzes, dead time, health lost by cause, time to
kill by enemy, per-hero damage/healing/score) and then every number with a
95% interval. `--bots`, `--idle`, `--pilot`, `--preset`, `--bare` work in
both modes. Reading the numbers: `docs/design/SIM_METRICS.md`.

### Headless Testing (Integration Tests)

The engine supports headless testing for automated verification of game logic without graphics.

**Run headless client:**
```bash
./build/HeadlessClient --frames 60 --log-events
```

**Opt in to HeadlessMovement** (requires an externally managed server on
localhost:1234). From the repository root, configure a separate build so the
regular `build/` keeps its default server-test exclusion:
```bash
cmake -S . -B build-integration \
  -DGAMBIT_ENABLE_SERVER_INTEGRATION_TESTS=ON
cmake --build build-integration --target Server test_headless_movement -j8
# Terminal 1, from repository root:
./build-integration/Server
# Terminal 2, from repository root:
(cd build-integration && ctest -L integration --output-on-failure)
```

These commands use system dependencies. If your setup needs a toolchain, add
`-DCMAKE_TOOLCHAIN_FILE=/absolute/path/to/toolchain.cmake` when configuring.
The option defaults to OFF: HeadlessMovement is not registered unless enabled.
`ctest -L integration` selects registered tests; it cannot enable a disabled
or unregistered test. CTest sets the test's working directory to the repository
root for assets. The server is not started/stopped by CTest. With the option ON,
unfiltered CTest runs in that build also include HeadlessMovement. To turn it
back off, run
`cmake -S . -B build-integration -DGAMBIT_ENABLE_SERVER_INTEGRATION_TESTS=OFF`.

Configuration regression only (no game dependencies or running server):
`python3 tests/test_server_integration_config.py -v`. Its CMake/CTest fixture
uses a stub executable, not the real multiplayer test; missing tools are
reported as skips.

### Headless Testing Features

- **EventCapture<T>**: Capture and assert on events during tests
- **InputScript**: Programmatically inject keyboard input
- **EventLogger**: Debug event streams with frame-by-frame logging
- **No graphics**: Runs completely headless (no SDL window, OpenGL, or ImGui)
- **CI/CD ready**: Can run in automated pipelines

See `.claude/skills/headless-test/SKILL.md` for detailed documentation.

### Testing Strategy

Following the Tiger Style approach:
- Extensive assertions in code to crash on invalid states
- Unit tests for core systems (EventBus, networking, prediction, etc.)
- Headless integration tests for multiplayer scenarios
- Event-driven assertions matching the engine's architecture

## Planned Features

See DESIGN.md for detailed requirements. Key upcoming features:

### Asset Pipeline
- **Tiled Integration**: Import maps from Tiled with custom metadata
- **Aseprite Integration**: Seamless sprite sheet importing
- **Rive Integration**: UI building and animation

### Gameplay Systems
- **Update/Render Loops**: Event-based architecture with 60 FPS update loop
- **Multiplayer**: 4-player co-op PvE with matchmaking
- **Physics**: TBD - may use a library if needed
- **Scene Graph**: Event-driven scene transitions

### Editor Support
- **Level Editor**: Tiled-based with custom object metadata
- **Fast Reload**: Quick build/boot for rapid playtesting

## Common Tasks with Claude Code

### Adding New Features

```
"Add a new rendering system component"
"Implement player movement with collision detection"
"Create an asset loader for Tiled maps"
```

Claude will explore the codebase, understand existing patterns, and implement features following the engine's architecture.

### Debugging

```
"Why are clients failing to connect to the server?"
"Find all network packet handling code"
"Trace the window event loop"
```

### Refactoring

```
"Extract common initialization code from client_main and server_main"
"Refactor the NetworkClient to use async events"
```

## Git Workflow

Current branch: `main`

The repository uses `main` as the primary branch. When creating pull requests, target `main`.

## Additional Resources

- **DESIGN.md**: Comprehensive design document with requirements, decisions, and work breakdown
- **Tiger Style**: https://github.com/tigerbeetle/tigerbeetle/blob/main/docs/TIGER_STYLE.md
- **ENet Documentation**: http://enet.bespin.org/
- **Tiled**: https://www.mapeditor.org/
- **Aseprite**: https://www.aseprite.org/
- **Rive**: https://rive.app/

## Notes for Claude

- **Design pillars first**: gameplay decisions follow `docs/design/PILLARS.md` and are logged in `docs/design/DECISIONS.md` (see Game Design Pillars above)
- This engine prioritizes **performance and debuggability** over convenience
- Follow the **Tiger Style** approach: assert aggressively, fail fast
- Maintain the **event-based architecture** - avoid coupling to update/render loops
- Keep code **simple and direct** - avoid unnecessary abstractions
- **No hot reload** - rely on fast build/boot cycles instead
- Games run at **fixed 60 FPS** - render loop can drop frames, update loop never does

## Active Technologies
- C++17 + SDL2 (Emscripten port), OpenGL/WebGL2, ENet (native), Emscripten WebSocket API (WASM), spdlog, ImGui, tmxlite, glm (001-wasm-cross-platform)
- Emscripten virtual filesystem (MEMFS) for bundled assets; native filesystem unchanged (001-wasm-cross-platform)

## Recent Changes
- 001-wasm-cross-platform: Added C++17 + SDL2 (Emscripten port), OpenGL/WebGL2, ENet (native), Emscripten WebSocket API (WASM), spdlog, ImGui, tmxlite, glm
