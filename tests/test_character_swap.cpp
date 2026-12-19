// Going back to the main menu mid-match lets a player pick a new character.
// The client sends characterId 0 ("left for the menu"); the server takes the
// player out of the fight, and the next pick drops them in at the ship.
// Leaving while down is no escape: they come back down where they fell.

#include <cassert>
#include <iostream>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Logger.h"
#include "MatchDirector.h"

namespace {

constexpr float TICK_MS = 1000.0f / 60.0f;
constexpr uint32_t HERO = 1;
constexpr uint32_t ALLY = 2;

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  AbilitySystem combat{players,  &enemies, &effects,
                       nullptr,  8000.0f,  4000.0f,
                       [](const GameEventPacket&) {}};
  MatchDirector director{players, &enemies, &combat, 0.0f,
                         0.0f,    8000.0f,  4000.0f, MatchDirector::Hooks{}};

  explicit World(bool start = true, uint32_t pick = Arena::CharacterId::Wade) {
    enemies.setCombat(&combat);
    if (!start) return;
    for (uint32_t id : {HERO, ALLY}) {
      join(id);
      director.onCharacterSelected(players[id], pick);
      director.onReady(players[id], true);  // the host's ready is Start
    }
    run(Arena::Intro::LENGTH * 1000.0f + 500.0f);
    assert(director.phase() == Arena::MatchPhase::Round);
  }

  void join(uint32_t id) {
    Player p;
    p.id = id;
    players[id] = p;
    director.onPlayerJoined(players[id]);
  }

  Player& hero() { return players[HERO]; }
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) {
      combat.update(TICK_MS);
      director.update(TICK_MS);
    }
  }
};

void pickIsLockedInTheFight() {
  World w;
  w.director.onCharacterSelected(w.hero(), Arena::CharacterId::Nyx);
  assert(w.hero().characterId == Arena::CharacterId::Wade);
  std::cout << "  pick is locked during a round\n";
}

void mainMenuFreesThePick() {
  World w;
  w.director.onCharacterSelected(w.hero(), 0);
  assert(w.hero().characterId == 0);
  w.director.onCharacterSelected(w.hero(), Arena::CharacterId::Nyx);
  assert(w.hero().characterId == Arena::CharacterId::Nyx);
  assert(w.hero().isAlive());
  const Arena::KitInfo* nyx = Arena::kitInfo(Arena::CharacterId::Nyx);
  assert(w.hero().maxHealth == nyx->maxHealth);
  // No free cooldown refresh: the new kit starts on cooldown.
  for (int slot = 0; slot < Arena::KIT_SLOT_COUNT; slot++) {
    assert(w.hero().cooldownMs[slot] == nyx->abilities[slot].cooldownMs);
  }
  std::cout << "  main menu frees the pick mid-round\n";
}

void leavingWhileDownComesBackDown() {
  // A hero with no death save (Wade's Beat the Count would keep him up).
  World w(true, Arena::CharacterId::Nolan);
  w.hero().x = 2500.0f;
  w.hero().y = 1800.0f;
  w.hero().health = 0.0f;
  w.run(100.0f);
  assert(w.hero().isDead());
  int deaths = w.hero().deaths;

  w.director.onCharacterSelected(w.hero(), 0);
  w.director.onCharacterSelected(w.hero(), Arena::CharacterId::Nyx);
  assert(w.hero().characterId == Arena::CharacterId::Nyx);
  assert(w.hero().isDead());
  assert(w.hero().x == 2500.0f && w.hero().y == 1800.0f);
  w.run(100.0f);
  assert(w.hero().deaths == deaths);  // not counted twice
  std::cout << "  leaving while down comes back down\n";
}

}  // namespace

void abandoningWhileOthersPlayKeepsTheirMatch() {
  // Issue #52: leaving never ends the match for the crew.
  World w;
  w.run(5000.0f);
  int round = w.director.round();
  w.director.onCharacterSelected(w.hero(), 0);  // to the main menu
  assert(w.director.isAway(HERO));
  w.director.onAbandon(w.hero());
  assert(!w.director.isAway(HERO));
  assert(w.director.phase() == Arena::MatchPhase::Round);
  assert(w.director.round() == round);
  assert(w.players[ALLY].characterId == Arena::CharacterId::Wade);
  std::cout << "  abandoning leaves the crew's match running\n";
}

void lastOneOutResetsTheMatch() {
  World w;
  w.director.onCharacterSelected(w.players[ALLY], 0);
  w.director.onCharacterSelected(w.hero(), 0);
  // Both away: the match waits for them (Rejoin).
  w.run(1000.0f);
  assert(w.director.phase() == Arena::MatchPhase::Round);
  w.director.onAbandon(w.players[ALLY]);
  assert(w.director.phase() == Arena::MatchPhase::Round);  // hero may return
  // Rejoin: back in the same match, at the ship, on cooldown.
  w.director.onCharacterSelected(w.hero(), Arena::CharacterId::Wade);
  assert(!w.director.isAway(HERO));
  assert(w.hero().characterId == Arena::CharacterId::Wade);
  w.director.onCharacterSelected(w.hero(), 0);
  w.director.onAbandon(w.hero());
  // Nobody is playing it and nobody can come back: a fresh lobby.
  assert(w.director.phase() == Arena::MatchPhase::Lobby);
  assert(w.director.round() == 0);
  std::cout << "  the last one to abandon resets the match\n";
}

void coopLobbyWaitsForTheHost() {
  // Co-op: picking does not start the run; the host's Start does.
  World w(false);
  w.join(HERO);
  w.join(ALLY);
  assert(w.director.hostId() == HERO);
  w.director.onCharacterSelected(w.players[HERO], Arena::CharacterId::Wade);
  w.director.onCharacterSelected(w.players[ALLY], Arena::CharacterId::Suds);
  w.run(3000.0f);
  assert(w.director.phase() == Arena::MatchPhase::Lobby);
  w.director.onReady(w.players[ALLY], true);  // not the host: just ready
  w.run(500.0f);
  assert(w.director.phase() == Arena::MatchPhase::Lobby);
  w.director.onReady(w.players[HERO], true);
  w.run(100.0f);
  assert(w.director.phase() == Arena::MatchPhase::Intro);
  std::cout << "  the co-op lobby waits for the host's Start\n";
}

void hostMustPickAndCanLeaveTheRole() {
  World w(false);
  w.join(HERO);
  w.join(ALLY);
  w.director.onCharacterSelected(w.players[ALLY], Arena::CharacterId::Suds);
  // A host who has not picked cannot start.
  w.director.onReady(w.players[HERO], true);
  w.run(500.0f);
  assert(w.director.phase() == Arena::MatchPhase::Lobby);
  // The host leaves: the next to have joined hosts. Alone now, the run
  // starts on the pick as it always has.
  w.players.erase(HERO);
  w.director.onPlayerLeft(HERO);
  assert(w.director.hostId() == ALLY);
  w.run(100.0f);
  assert(w.director.phase() == Arena::MatchPhase::Intro);
  std::cout << "  the host must pick; when they leave, the next one hosts\n";
}

void startingLeavesLatePickersToDropIn() {
  World w(false);
  w.join(HERO);
  w.join(ALLY);
  w.director.onCharacterSelected(w.players[HERO], Arena::CharacterId::Wade);
  w.director.onReady(w.players[HERO], true);
  w.run(Arena::Intro::LENGTH * 1000.0f + 500.0f);
  assert(w.director.phase() == Arena::MatchPhase::Round);
  assert(w.players[ALLY].characterId == 0);
  w.director.onCharacterSelected(w.players[ALLY], Arena::CharacterId::Suds);
  assert(w.players[ALLY].characterId == Arena::CharacterId::Suds);
  std::cout << "  whoever is still choosing joins once the run is on\n";
}

int main() {
  Logger::init();
  std::cout << "Character swap\n";
  pickIsLockedInTheFight();
  mainMenuFreesThePick();
  leavingWhileDownComesBackDown();
  abandoningWhileOthersPlayKeepsTheirMatch();
  lastOneOutResetsTheMatch();
  coopLobbyWaitsForTheHost();
  hostMustPickAndCanLeaveTheRole();
  startingLeavesLatePickersToDropIn();
  std::cout << "All character-swap tests passed\n";
  return 0;
}
