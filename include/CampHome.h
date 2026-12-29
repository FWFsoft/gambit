#pragma once

// The home screen's rules: what you can play from the camp, who sits at the
// fire for each choice, and how the fire flickers. No window needed, so it is
// tested (tests/test_camp_home.cpp). UISystem::renderHomeScreen draws it with
// CampScene (the picture) and CampMenu (the words and buttons).

#include <array>
#include <cassert>
#include <cmath>
#include <string>
#include <vector>

#include "ArenaData.h"
#include "CampLayout.h"
#include "HomeScreen.h"
#include "Text.h"

namespace CampHome {

// What Play starts, top to bottom.
enum class Choice {
  Solo,      // Instance 0 on this machine, with CPU heroes
  Training,  // dummies, alone
  Direct,    // join a host
  Dungeon,   // the browser's one mode, on its in-page server
};

struct ChoiceInfo {
  Choice choice;
  Text::Id label;
  Text::Id hint;
};

inline std::vector<ChoiceInfo> choices(const HomeScreen::Platform& platform) {
  // The browser has no second process to start and no host to reach.
  if (platform.browser) {
    return {{Choice::Dungeon, Text::Id::HomeDungeon, Text::Id::HomeSoloHint}};
  }
  return {
      {Choice::Solo, Text::Id::HomeSolo, Text::Id::HomeSoloHint},
      {Choice::Training, Text::Id::LobbyTraining, Text::Id::LobbyTrainingHint},
      {Choice::Direct, Text::Id::LobbyDirect, Text::Id::LobbyDirectHint},
  };
}

// The choice Play is on when the screen first shows: Direct when this client
// is already talking to a host or has one saved, else a run with CPU heroes.
inline Choice startingChoice(const HomeScreen::Platform& platform,
                             bool embeddedServer, bool hostSaved) {
  if (platform.browser) return Choice::Dungeon;
  return !embeddedServer || hostSaved ? Choice::Direct : Choice::Solo;
}

// ---- Who sits at the fire --------------------------------------------------

// The hero you are until you have picked one, and the CPU heroes that fill
// empty roles (MatchDirector::fillCrew), by seat.
constexpr uint32_t DEFAULT_HERO = Arena::CharacterId::Volgore;
inline constexpr std::array<uint32_t, Camp::SEATS> CPU_HEROES = {
    Arena::CharacterId::Isaac, Arena::CharacterId::Volgore,
    Arena::CharacterId::Mina, Arena::CharacterId::Zephyr};

enum class Who {
  Nobody,  // this choice has no room for one
  You,
  Player,  // another human this client knows of
  Cpu,
  Open,  // free for someone who joins
};

struct Seat {
  Who who = Who::Nobody;
  uint32_t hero = 0;  // 0: not chosen, or nobody
  std::string name;   // a Player's name
};

struct Other {
  std::string name;
  uint32_t hero = 0;
};

inline uint32_t yourHero(uint32_t last) {
  return last != 0 && Arena::kitInfo(last) && Arena::isOnRoster(last)
             ? last
             : DEFAULT_HERO;
}

// The four seats, in Camp::SEAT_ROLES order. You sit in your hero's role.
// Other humans take their hero's seat, or the first free one while they have
// not picked (or you hold their role); those with no seat left are dropped.
inline std::array<Seat, Camp::SEATS> crew(uint32_t you, Choice choice,
                                          const std::vector<Other>& others) {
  std::array<Seat, Camp::SEATS> seats;
  const Arena::KitInfo* kit = Arena::kitInfo(you);
  assert(kit && "your hero has a kit");
  seats[Camp::seatOf(Arena::crewRole(*kit))] = {Who::You, you, ""};
  if (choice == Choice::Training) return seats;
  if (choice != Choice::Solo) {
    for (const Other& other : others) {
      const Arena::KitInfo* theirs = Arena::kitInfo(other.hero);
      int at = theirs ? Camp::seatOf(Arena::crewRole(*theirs)) : 0;
      const bool own = theirs && seats[at].who == Who::Nobody;
      for (at = own ? at : 0; at < Camp::SEATS; at++) {
        if (seats[at].who == Who::Nobody) break;
      }
      if (at == Camp::SEATS) continue;
      seats[at] = {Who::Player, own ? other.hero : 0, other.name};
    }
  }
  for (int i = 0; i < Camp::SEATS; i++) {
    if (seats[i].who != Who::Nobody) continue;
    if (choice == Choice::Direct) {
      seats[i].who = Who::Open;
    } else {
      seats[i] = {Who::Cpu, CPU_HEROES[i], ""};
    }
  }
  return seats;
}

// ---- The fire --------------------------------------------------------------

// Drawings of the flame per second: on twos, like the cel anime it copies.
constexpr float FIRE_FPS = 12.0f;

// How high the fire burns, 0..1, `t` seconds in.
inline float fireHeight(float t) {
  return 0.5f +
         0.5f * (0.5f * std::sin(t * 9.1f) + 0.3f * std::sin(t * 14.7f + 2.0f) +
                 0.2f * std::sin(t * 23.3f + 4.0f));
}
// Its light on everything: a tremble, never a flash (the swing is small).
constexpr float DIMMEST = 0.90f, BRIGHTEST = 1.06f;
inline float firelight(float t) {
  return DIMMEST + (BRIGHTEST - DIMMEST) * fireHeight(t);
}
// How far the flame's middle moves, in the scene's pixels.
inline float fireSway(float t) { return 3.0f * std::sin(t * 7.3f + 1.0f); }

}  // namespace CampHome
