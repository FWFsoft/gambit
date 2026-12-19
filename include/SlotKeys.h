#pragma once

// The label on an ability's button, for each control scheme. The HUD bar
// (ArenaHud.cpp) and the Heroes page (HeroesPage.cpp) both read these, so a
// remapped key is changed in one place.

#include "ArenaData.h"

namespace SlotKeys {

enum class Scheme { Classic, Modern, Controller };

namespace detail {
inline const char* const KEYBOARD[Arena::SLOT_COUNT] = {
    "LMB", "RMB", "Q", "SHIFT", "E", "", "", "", "", "D", "", "", "", "", ""};
// Twelve-slot kits (VOLGORE_KIT.md): Q W E R D F, and each with Shift.
inline const char* const TWELVE[Arena::SLOT_COUNT] = {
    "AUTO", "Q", "W", "E", "", "S+Q", "S+W", "S+E",
    "R",    "",  "D", "F", "S+R", "S+D", "S+F"};
inline const char* const PAD[Arena::SLOT_COUNT] = {
    "RT", "LT", "RB", "A", "LB", "-", "-", "-", "-", "-", "-", "-", "-", "-", "-"};
// A twelve-slot kit on a controller: RT auto, X Y B = Q W E, RB R, A D,
// LB F, and LT held is Shift.
inline const char* const PAD_TWELVE[Arena::SLOT_COUNT] = {
    "RT", "X", "Y",  "B",  "",       "LT+X", "LT+Y", "LT+B",
    "RB", "",  "A",  "LB", "LT+RB", "LT+A", "LT+LB"};
}  // namespace detail

// The key a slot is on. A controller shows its buttons. Otherwise the scheme
// decides: classic has no key for the auto-attack (RMB on an enemy, or A then
// LMB) when the hero has one, and the second ability on W.
inline const char* label(int slot, Scheme scheme, bool twelveSlot,
                         bool hasAutoAttack) {
  if (slot < 0 || slot >= Arena::SLOT_COUNT) return "";
  if (scheme == Scheme::Controller) {
    return twelveSlot ? detail::PAD_TWELVE[slot] : detail::PAD[slot];
  }
  if (twelveSlot) return detail::TWELVE[slot];
  if (scheme == Scheme::Classic && slot == 0 && hasAutoAttack) return "AUTO";
  if (scheme == Scheme::Classic && slot == 1) return "W";
  return detail::KEYBOARD[slot];
}

}  // namespace SlotKeys
