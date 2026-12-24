#pragma once

#include <string>

#include "Prompts.h"

class ArenaClient;
class ClientPrediction;

namespace Prompts {

// Everything a client needs for one-time prompts, in one place so the
// native and browser clients cannot drift apart: loads and checks
// assets/prompts.csv (exits on bad data), opens this player's "seen" file,
// watches the match for the triggers (see Prompts.h), and draws the prompt.
// Call once, after the arena client and prediction exist; they must outlive
// the game loop.
//
// Prompts are OFF until `enabled` (the tutorial run turns them on, or
// --prompts): a normal run never shows one. `reset` forgets what this
// player has seen (--prompts-reset). `couchSlot` keeps one file per window
// on one machine, as the rejoin token does (-1: the single client).
void setUpClient(ArenaClient& arena, ClientPrediction& prediction,
                 int couchSlot, bool enabled, bool reset);

// The tutorial run's switch.
void setEnabled(bool on);

// Once a frame from the HUD: takes the dismiss key and button, and draws the
// live prompt (nothing while a camera moment, pause or the like holds it).
// The prompts' clock is the game's update step, not this call.
void frame();

// Where this player's seen file lives (GAMBIT_PROMPTS_SEEN_FILE overrides).
std::string seenFilePath(int couchSlot);

}  // namespace Prompts
