#pragma once

// Drawing a hero's tutorial over the HUD (HeroTutorial.h runs it).

#include <imgui.h>

#include <cstdint>
#include <functional>

namespace HeroTutorial {

// Where on the screen the two things to light up are.
struct Spots {
  bool target = false;
  ImVec2 at;  // who to use it on
  // The button is pressed and its shape is on the ground, waiting for the
  // click: the screen is not dimmed over it.
  bool aiming = false;
  bool tile = false;
  ImVec2 tileMin, tileMax;  // the button on the ability bar
  // The hero's health and resource: what the choice is made on. It stays
  // readable, but nothing points at it.
  bool gauge = false;
  ImVec2 gaugeMin, gaugeMax;  // above the ability bar, never beside it
};

// Once a frame, after the HUD. Draws nothing when no tutorial runs.
void frame(uint32_t hero, bool modernControls, const Spots& spots);

// What the Leave button does (UISystem: back to the Heroes page).
void onLeave(std::function<void()> then);

}  // namespace HeroTutorial
