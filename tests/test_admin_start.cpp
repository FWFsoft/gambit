// A hosted run (MatchDirector::fullCrewHumans, the Server binary with
// --instance): it starts by itself when four humans have locked in; with
// fewer, only an admin client's Start counts, host or not, and CPU heroes
// take the empty roles. Off (the default, and Solo, Training, the sim) the
// old start is untouched.

#undef NDEBUG
#include <cassert>
#include <cstdint>
#include <iostream>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "LobbyStart.h"
#include "Logger.h"
#include "MatchDirector.h"
#include "NetworkProtocol.h"

namespace {

constexpr float TICK_MS = 1000.0f / 60.0f;

uint32_t heroForRole(int index) {
  const Arena::Archetype role = Arena::CREW_ROLES[index];
  for (uint32_t id : Arena::charactersForRole(role)) {
    if (Arena::isOnRoster(id)) return id;
  }
  assert(false && "a rostered hero for every crew role");
  return 0;
}

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  AbilitySystem combat{players,  &enemies, &effects,
                       nullptr,  8000.0f,  4000.0f,
                       [](const GameEventPacket&) {}};
  MatchDirector director{players, &enemies, &combat, 0.0f,
                         0.0f,    8000.0f,  4000.0f, MatchDirector::Hooks{}, true};

  explicit World(int needed) {
    MatchDirector::fullCrewHumans = needed;
    enemies.setCombat(&combat);
  }
  ~World() { MatchDirector::fullCrewHumans = 0; }

  void join(uint32_t id) {
    Player p;
    p.id = id;
    players[id] = p;
    director.onPlayerJoined(players[id]);
  }
  void lock(uint32_t id, int role) {
    director.onCharacterSelected(players[id], heroForRole(role));
    assert(players[id].characterId != 0);
  }
  void leave(uint32_t id) {
    players.erase(id);
    director.onPlayerLeft(id);
  }
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) {
      combat.update(TICK_MS);
      director.update(TICK_MS);
    }
  }
  bool inLobby() const {
    return director.phase() == Arena::MatchPhase::Lobby;
  }
  int cpus() const {
    int n = 0;
    for (const auto& [id, p] : players) n += isCpuPlayer(id) ? 1 : 0;
    return n;
  }
};

void fourLockedStartByThemselves() {
  World w(4);
  for (uint32_t id = 1; id <= 4; id++) w.join(id);
  for (uint32_t id = 1; id <= 3; id++) w.lock(id, static_cast<int>(id) - 1);
  w.run(2000.0f);
  assert(w.inLobby());  // three of four: waiting
  w.lock(4, 3);
  w.run(100.0f);
  assert(!w.inLobby());
  assert(w.cpus() == 0);
  std::cout << "  four locked in: starts by itself, no CPU\n";
}

void notAnAdminCannotStartEarly() {
  World w(4);
  for (uint32_t id = 1; id <= 3; id++) {
    w.join(id);
    w.lock(id, static_cast<int>(id) - 1);
  }
  // The host (id 1) and a plain player press Start: nothing.
  w.director.onReady(w.players[1], true, false);
  w.director.onReady(w.players[2], true, false);
  w.run(1000.0f);
  assert(w.inLobby());
  std::cout << "  three locked in, nobody an admin: still waiting\n";
}

void adminStartsWithOneTwoOrThree() {
  for (int humans = 1; humans <= 3; humans++) {
    World w(4);
    for (int i = 1; i <= humans; i++) {
      w.join(static_cast<uint32_t>(i));
      w.lock(static_cast<uint32_t>(i), i - 1);
    }
    // The admin is the last to join, not the host.
    w.director.onReady(w.players[static_cast<uint32_t>(humans)], true, true);
    w.run(100.0f);
    assert(!w.inLobby());
    assert(w.cpus() == 4 - humans);
  }
  std::cout << "  an admin starts with 1, 2 or 3 humans; CPUs fill the rest\n";
}

void adminMustBeLockedIn() {
  World w(4);
  w.join(1);
  w.join(2);
  w.lock(1, 0);
  w.director.onReady(w.players[2], true, true);  // admin, but not locked in
  w.run(500.0f);
  assert(w.inLobby());
  w.lock(2, 1);
  w.director.onReady(w.players[2], true, true);
  w.run(100.0f);
  assert(!w.inLobby());
  std::cout << "  an admin who has not locked in cannot start\n";
}

void dropAfterLockingInWaitsAgain() {
  World w(4);
  for (uint32_t id = 1; id <= 4; id++) w.join(id);
  for (uint32_t id = 1; id <= 3; id++) w.lock(id, static_cast<int>(id) - 1);
  w.leave(2);
  w.join(5);
  w.lock(5, 3);
  w.run(500.0f);
  assert(w.inLobby());  // 3 locked again: 1, 3, 5
  std::cout << "  someone drops after locking in: back to waiting\n";
}

void adminLeavesNobodyElseCanStart() {
  World w(4);
  for (uint32_t id = 1; id <= 3; id++) {
    w.join(id);
    w.lock(id, static_cast<int>(id) - 1);
  }
  w.leave(3);  // the admin goes before pressing Start
  w.director.onReady(w.players[1], true, false);
  w.run(500.0f);
  assert(w.inLobby());
  std::cout << "  the admin leaves: the rest keep waiting\n";
}

void offKeepsTheOldStart() {
  World w(0);
  w.join(1);
  w.lock(1, 0);
  w.run(100.0f);
  assert(!w.inLobby());  // alone: starts on the pick, as Solo does
  World co(0);
  co.join(1);
  co.join(2);
  co.lock(1, 0);
  co.lock(2, 1);
  co.run(500.0f);
  assert(co.inLobby());
  co.director.onReady(co.players[2], true, true);  // admin claim: ignored
  co.run(100.0f);
  assert(co.inLobby());
  co.director.onReady(co.players[1], true, false);  // the host's Start
  co.run(100.0f);
  assert(!co.inLobby());
  std::cout << "  rule off: Solo and the host's Start work as before\n";
}

void clientView() {
  // Hosted (crewNeeded 4), admin off: no Start, a waiting line, no CPU talk,
  // even alone and even for the host.
  for (int humans = 1; humans <= 4; humans++) {
    for (bool host : {false, true}) {
      const auto v = LobbyStart::view(4, false, humans, host);
      assert(v.coop && !v.canStart && v.waitingForCrew && !v.mentionCpu);
    }
  }
  // Hosted, admin on: Start for the admin whether or not they are the host.
  for (int humans = 1; humans <= 4; humans++) {
    for (bool host : {false, true}) {
      const auto v = LobbyStart::view(4, true, humans, host);
      assert(v.coop && v.canStart && !v.waitingForCrew && v.mentionCpu);
    }
  }
  // Not hosted (Solo, Training, embedded), whatever the admin setting: alone
  // there is no coop lobby; with friends only the host starts, as before.
  for (bool admin : {false, true}) {
    const auto alone = LobbyStart::view(0, admin, 1, true);
    assert(!alone.coop && !alone.canStart && !alone.waitingForCrew);
    assert(alone.mentionCpu);
    const auto host = LobbyStart::view(0, admin, 2, true);
    assert(host.coop && host.canStart && !host.waitingForCrew);
    const auto guest = LobbyStart::view(0, admin, 2, false);
    assert(guest.coop && !guest.canStart && !guest.waitingForCrew);
  }
  std::cout << "  the client shows Start only where the rule says\n";
}

void packets() {
  PlayerReadyPacket p;
  p.admin = 1;
  const auto bytes = serialize(p);
  assert(bytes.size() == PLAYER_READY_BYTES);
  const auto back = deserializePlayerReady(bytes.data(), bytes.size());
  assert(back.ready == 1 && back.admin == 1);
  PlayerReadyPacket plain;
  assert(deserializePlayerReady(serialize(plain).data(), PLAYER_READY_BYTES)
             .admin == 0);
  MatchStatePacket m;
  m.crewNeeded = 4;
  const auto mb = serialize(m);
  assert(deserializeMatchState(mb.data(), mb.size()).crewNeeded == 4);
  std::cout << "  the ready and match packets carry admin and crewNeeded\n";
}

// First boot (TitleScreen.h): the pick starts the instance run with the whole
// crash, which nobody can skip, on a crew filled around Wade. Other instance
// runs still go straight in.
void openingCrashPlaysThrough() {
  MatchDirector::instanceMode = true;
  MatchDirector::openingCrash = true;
  {
    World w(0);
    w.join(1);
    w.director.onCharacterSelected(w.players[1], Arena::CharacterId::Wade);
    assert(w.players[1].characterId == Arena::CharacterId::Wade);
    w.run(1000.0f);
    assert(w.director.phase() == Arena::MatchPhase::Intro);
    assert(w.cpus() == 3);
    w.director.onReady(w.players[1], true, false);  // skip: refused
    w.run((Arena::Intro::LENGTH - 2.0f) * 1000.0f);
    assert(w.director.phase() == Arena::MatchPhase::Intro);
    w.run(1500.0f);
    assert(w.director.phase() == Arena::MatchPhase::Round);
    // Given up: the lobby after it starts runs as usual.
    w.director.onAbandon(w.players[1]);
    assert(w.inLobby() && !MatchDirector::openingCrash);
    w.director.onCharacterSelected(w.players[1], Arena::CharacterId::Wade);
    w.run(100.0f);
    assert(w.director.phase() == Arena::MatchPhase::Round);
  }
  MatchDirector::instanceMode = false;
  std::cout << "  first boot: the crash plays through, then the run\n";
}

}  // namespace

int main() {
  Logger::init();
  std::cout << "Admin start\n";
  fourLockedStartByThemselves();
  notAnAdminCannotStartEarly();
  adminStartsWithOneTwoOrThree();
  adminMustBeLockedIn();
  dropAfterLockingInWaitsAgain();
  adminLeavesNobodyElseCanStart();
  offKeepsTheOldStart();
  clientView();
  packets();
  openingCrashPlaysThrough();
  std::cout << "All admin-start tests passed\n";
  return 0;
}
