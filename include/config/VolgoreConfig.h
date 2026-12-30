#pragma once

// When Volgore's big moves land, after the key (docs/design/VOLGORE_KIT.md).
// The kit (src/CharacterKits.cpp) and the effects (src/HeroFx.cpp,
// src/ArenaView.cpp) both read these. They follow his clips
// (tools/sprite_forge/actors/volgore.py), which run at 24 frames a second:
// change a clip's parts and these change with it.

namespace Config {
namespace Volgore {

// Chain Drag: his arm is out and the hooks bite; a beat later he hauls, and
// they come with him (AbilitySystem::pullEnemy takes DRAG_PULL_MS).
constexpr float DRAG_BITE_MS = 170.0f;
constexpr float DRAG_HAUL_MS = 290.0f;
constexpr float DRAG_PULL_MS = 240.0f;
constexpr int DRAG_CHAINS = 5;
constexpr float DRAG_STOP_PX = 46.0f;  // where what he pulls ends up

// Gore: the hooks go in, he grips, then tears them apart. They bleed at the
// tear, and the hooks are at the edges of the cone GORE_SPLIT_MS after it.
constexpr float GORE_BITE_MS = 100.0f;
constexpr float GORE_TEAR_MS = 210.0f;
constexpr float GORE_SPLIT_MS = 110.0f;

// Into the Red, pressed: he rears back, then slams down.
constexpr float PRESS_SLAM_MS = 330.0f;
// Into the Red, refusing a killing blow: he buckles, then tears himself up.
constexpr float SAVE_BURST_MS = 620.0f;
constexpr float SAVE_DARK = 0.62f;        // the world, for the player himself
constexpr float SAVE_DARK_ALLY = 0.18f;   // and for everyone else

constexpr float PRESS_SHAKE = 7.0f;
constexpr float SAVE_SHAKE = 10.0f;
constexpr float FILLED_SHAKE = 6.0f;

}  // namespace Volgore
}  // namespace Config
