// Headless match simulator.
//
// Runs the real server (ServerGameState + AbilitySystem + EnemySystem +
// MatchDirector) with bot players driving the same ClientInput packets a
// client would send, at many times real time. No window, no sockets.
//
// It exists to answer "does a whole match hang together?" quickly: do rounds
// advance, does anything crash or stall, roughly how do the characters
// compare. It is not a balance oracle: the bots are simple.
//
// What it measures (default): the instance run, the mode the team plays.
// The crew (Volgore, Isaac, Mina, Zephyr, the roster of four) runs the
// planned pulls of Instance 0 (all three segments, 18 steps with the
// bosses) on assets/maps/instance0_rooms.tmx,
// each CPU on the crew brain (assets/ai/crew/*.xml), with permadeath (only
// Isaac's Rekindle brings a hero back, once each; a wipe ends the run).
// A run is WON when the boss falls and nobody wiped. `--seeds N` plays N
// seeds (about 30 s of CPU each) and prints a headline (wins, pulls
// cleared, wipes by step, time per pull, deaths, battle rezzes, dead time,
// health lost by cause, time to kill by enemy, per-hero DPS/HPS/damage/
// healing/score) and then every number as a mean with a 95% interval.
// The old arena match (arena.tmx, three rounds and a boss, the legacy crew
// Suds, Gravon, Isaac, Zephyr on the legacy pilots) is --legacy-arena; all
// the options below that belong to it say so.
//
// Usage:
//   ArenaSim [--seed N] [--seeds N] [--metrics out.json]   (instance run)
//            [--bots Volgore,Isaac,Mina,Zephyr] [--no-brain]
//            [--idle Name] [--pilot Name:0..100] [--preset Name=Build]
//            [--bare Name] [--enemy-damage x] [--no-party-healing] [--god]
//   ArenaSim --legacy-arena [--bots Suds,Gravon,Isaac,Zephyr] [--map
//   assets/maps/arena.tmx]
//            (assets/maps/planet.tmx: the real map, with water; about 7 s of
//            CPU per seed against arena.tmx's 3 s)
//            [--slow-tick-ms 250] (report ticks slower than this on stderr)
//            [--pilot Name:0..100] [--no-party-healing]
//            [--prevented-share 1.25] [--control-share 1.0] [--save-score 40]
//            [--enemy-damage 1.0] [--question-damage x] [--roaming-packs]
//            [--no-prowlers]
//            [--wound-refresh 0|1] [--wound-cap N] [--wound-cap-all N]
//            [--wound-scale 0|1]
//            [--rounds N]     (stop at the end of N rounds, before the boss)
//            [--god] [--minutes 20] [--seed N] [--quiet] [--expect victory]
//            [--matches N]  (play N matches in a row on one server; maps with
//                            several crash sites land somewhere new each time)
//            [--juggernaut] (issue #111: a Juggernaut near the ship each
//                            round, another 6 s after each kill; the bots
//                            focus it; reports how each one went)
//            [--behemoth]   (issue #109: the same for a Behemoth, 900 px
//                            from the ship; the Defender bot body-blocks
//                            it; reports ship damage and hold time)
//            [--warden]     (issue #108: a Warden and three prisoners
//                            500 px out each round; reports prisoners
//                            freed, time to expose it and to kill it)
//            [--diver]      (issue #107: a Diver 900 px out each round,
//                            the next 6 s after one is caught; reports
//                            leaps, catches and heroes it downed)
//            [--channeler]  (issue #110: a Channeler and four grunts 500 px
//                            out each round; the Playmaker bot goes for
//                            its cast; reports rallies stopped/finished)
//            [--no-questions] (issue #119: no enemy questions in raids
//                            and stray packs, the baseline; otherwise every
//                            match reports which came and how they went)
//            [--pack N]     (Mythic+ spike, docs/design/MPLUS_SPIKE.md: N pulls
//                            of the M+ pack, 650 px from the ship, the crew
//                            healed and gathered before each; default crew
//                            Volgore,Isaac,Mina,Zephyr; reports time to
//                            kill, wipes, who took the damage, interrupts)
//            [--instance]   (INSTANCE_0.md: the planned route of all three
//                            segments (15 pulls, three bosses) on
//                            instance0.tmx, the crew set down 12 m short of
//                            each, the tank tagging its packs; permadeath: the
//                            living are healed between pulls, the dead stay
//                            dead, a wipe ends the run; reports rotation cycles
//                            before the first kill, volleys kicked, deaths,
//                            healer spikes)
//            [--idle Name]  (that bot follows the crew but never attacks
//                            or blocks: "what if this archetype idles?")
//            [--preset Name=Build] (G5 build lab: that bot gets the build's
//                            whole end state as round 1 starts, by name or
//                            spec number 1..18, and never slots again)
//            [--bare Name]  (that bot keeps an empty suit: its bare kit)
//            [--tier3-cap N] [--hv-max N] (breadth rules, G5 #127: tier-3
//                            talents a suit holds, 0 = no limit; genera and
//                            buffs Hybrid Vigor counts in all, 10 = no limit)
//            [--seeds N]    (balance table, issue #113: play one match on
//                            each of N seeds, starting at --seed, and print
//                            per-hero averages; implies --quiet)
//
// Exit code is non-zero if the match does not finish in time, or if
// --expect is given and the result differs.

#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "CameraMoment.h"
#include "CollisionSystem.h"
#include "CpuBuilds.h"
#include "CrewBrain.h"
#include "CrewPilot.h"
#include "EnemySystem.h"
#include "EventBus.h"
#include "HealthLedger.h"
#include "InMemoryChannel.h"
#include "Infusions.h"
#include "ItemRegistry.h"
#include "Logger.h"
#include "MapSelectionState.h"
#include "MatchDirector.h"
#include "MovementInput.h"
#include "NetworkProtocol.h"
#include "NetworkServer.h"
#include "PathFinder.h"
#include "ServerGameState.h"
#include "TerrainGrid.h"
#include "TiledMap.h"
#include "WalkBlocker.h"
#include "WorldConfig.h"
#include "config/EffectConfig.h"
#include "config/TimingConfig.h"
#include "sim_metrics.h"
#include "transport/InMemoryServerTransport.h"

namespace {

struct Bot {
  uint32_t id = 0;
  uint32_t characterId = 0;
  std::string name;
  bool sentCharacter = false;
  float slotTimerMs = 0.0f;
  bool gaveSuit = false;  // --suits: handed out once the match is on
  CrewPilot pilot;
  float lastAttackCooldownMs = 0.0f;  // counts auto-attack swings
  bool idle = false;  // --idle: moves with the crew, never attacks
  int build = 0;      // CpuBuilds index (H3, #123), chosen per match
  // G5 (#127) build lab: --preset hands this bot its build's whole end
  // state when the first round starts; --bare keeps the suit empty. Either
  // way the bot never slots or combines after that.
  bool preset = false;
  bool presetDone = false;
  bool frozenSuit = false;
  // stats
  int abilityCasts[Arena::SLOT_COUNT] = {0, 0, 0, 0, 0};
};

uint32_t characterIdByName(const std::string& name) {
  // Preserve the name used by existing simulation commands.
  if (name == "Presidente") return Arena::CharacterId::Presidente;
  for (auto role : Arena::CREW_ROLES) {
    for (uint32_t id : Arena::charactersForRole(role)) {
      if (name == Arena::kitInfo(id)->name) return id;
    }
  }
  return 0;
}

void sendPacket(uint32_t clientId, const std::vector<uint8_t>& data) {
  EventBus::instance().publish(
      NetworkPacketReceivedEvent{clientId, data.data(), data.size()});
}

class Simulation {
 public:
  Simulation(const std::string& mapPath, unsigned seed,
             bool managedCrew = false)
      : rng(seed), seedValue(seed) {
    channel = createInMemoryChannel();
    server = std::make_unique<NetworkServer>(
        std::make_unique<InMemoryServerTransport>(channel));
    server->initialize("sim", 0);

    bool loaded = map.load(mapPath);
    if (!loaded) {
      std::fprintf(stderr, "failed to load map %s\n", mapPath.c_str());
      std::exit(2);
    }
    // The game's camera moments (Boss 1's reveal plays on the instance map,
    // as it does in a real run: the crew is held a few seconds).
    {
      static const bool momentsLoaded = [] {
        CameraMoments::Table moments;
        std::string error;
        if (!CameraMoments::loadFile("assets/camera_moments.csv", moments,
                                     error)) {
          std::fprintf(stderr, "camera moments: %s\n", error.c_str());
          std::exit(2);
        }
        CameraMoments::setTableForTests(moments);
        return true;
      }();
      (void)momentsLoaded;
    }
    collision = std::make_unique<CollisionSystem>(map.getCollisionShapes(),
                                                  &map.terrain());
    WorldConfig world(map.getWorldWidth(), map.getWorldHeight(),
                      collision.get(), &map);
    state = std::make_unique<ServerGameState>(server.get(), world, managedCrew,
                                              seed);
    // The way out of a won run (RunExit.h) waits for humans to walk to it,
    // then goes home to the lobby. The sim's crew never walks there, so the
    // exit stays shut and a won run restarts, as --autoplay does: the walk
    // check's "a fresh run started after the win" depends on it.
    if (MatchDirector::instanceMode) {
      state->getMatchDirector()->setExitEnabled(false);
    }
  }

  bool setPilotSkill(const std::string& name, int skill) {
    for (Bot& bot : bots) {
      if (bot.name != name) continue;
      bot.pilot.setSkill(skill);
      return true;
    }
    return false;
  }

  void addBot(const std::string& name) {
    Bot bot;
    bot.id = static_cast<uint32_t>(bots.size() + 1);
    bot.name = name;
    bot.characterId = characterIdByName(name);
    // Its own stream, so the choice does not move the fight's randomness.
    std::mt19937 buildRng(seedValue * 1009u + bot.id);
    bot.build = CpuBuilds::chooseBuildFor(bot.characterId, buildRng);
    EventBus::instance().publish(ClientConnectedEvent{bot.id});
    bots.push_back(std::move(bot));
  }

  // --human Name: that bot stands in for the human player; the others are
  // CPUs (they follow it, as server CPUs follow a person). False if no such
  // bot.
  bool setHuman(const std::string& name) {
    for (Bot& bot : bots) {
      if (bot.name == name) humanId = bot.id;
    }
    if (humanId == 0) return false;
    for (Bot& bot : bots) bot.pilot.setCpuCheck(cpuCheck());
    return true;
  }
  std::function<bool(uint32_t)> cpuCheck() const {
    const uint32_t human = humanId;
    return [human](uint32_t id) { return id != human; };
  }
  uint32_t human() const { return humanId; }
  // --brain: the CPU bots run on the crew brain (CrewBrain.h).
  void enableBrain() {
    brain = std::make_unique<CrewBrain>(
        collision.get(), static_cast<float>(map.getWorldWidth()),
        static_cast<float>(map.getWorldHeight()));
    brain->setCpuCheck(cpuCheck());
    for (Bot& bot : bots) {
      if (bot.id != humanId) bot.pilot.setBrain(brain.get());
    }
  }
  CrewBrain* crewBrain() { return brain.get(); }
  const CollisionSystem* collisionSystem() const { return collision.get(); }

  // --instance --walk: a hero walking a planned path (the route's walk
  // check). While it has one, its move input comes from the path instead of
  // its pilot, and it presses nothing: a player clicking to move.
  struct Walk {
    std::vector<Path::Point> pts;
    size_t next = 0;
    float best = 1e9f;
    int stalled = 0;
    bool done = false, stuck = false;
    int replans = 0;  // stalled and planned again from where it stood
    int sidestepTicks = 0, sidesteps = 0;  // wiggling off a corner
    float goalX = 0.0f, goalY = 0.0f;
    float metres = 0.0f;
    float lastX = 0.0f, lastY = 0.0f;
    bool hold = false;     // ahead of the tank: wait for it to lead
    Path::BlockedFn body;  // the hero's own body against walls
  };
  std::map<uint32_t, Walk> walks;

  void setGodMode() { godMode = true; }
  // --suits: every bot starts with one of every infusion at every grade,
  // so the graded effects run in real fights.
  void setFullSuits() { fullSuits = true; }
  void setIdle(const std::string& name) {
    for (Bot& bot : bots) bot.idle = bot.idle || bot.name == name;
  }
  // --preset Name=Build / --bare Name (G5, #127). False if no such bot.
  bool setPreset(const std::string& name, int build) {
    for (Bot& bot : bots) {
      if (bot.name != name) continue;
      bot.build = build;
      bot.preset = true;
      bot.frozenSuit = true;
      return true;
    }
    return false;
  }
  bool setBare(const std::string& name) {
    for (Bot& bot : bots) {
      if (bot.name != name) continue;
      bot.frozenSuit = true;
      return true;
    }
    return false;
  }

  void step() {
    if (brain) {
      brain->setObjectives(state->getObjectiveSystem());
      brain->setEffects(state->getEffectManager());
      brain->setCombat(state->getAbilitySystem());
      brain->update(state->getPlayers(), state->getEnemySystem()->getEnemies(),
                    state->getMatchDirector()->buildState(),
                    Config::Timing::TARGET_DELTA_MS);
    }
    for (Bot& bot : bots) driveBot(bot);
    EventBus::instance().publish(
        UpdateEvent{Config::Timing::TARGET_DELTA_MS, tick++});
    logListener();
    drainOutbound();
  }

  // --sfx-log FILE: every game event the server sends, and where the named
  // bot (the stand-in for the local player) is each tick, as text lines for
  // tools/sfx_audit.cpp. "L tick id x y" / "E tick kind src enemy x y x2 y2
  // value value2 param param2 extra".
  bool openSfxLog(const std::string& path, const std::string& listener) {
    for (const Bot& bot : bots) {
      if (listener.empty() || bot.name == listener) {
        sfxListener = bot.id;
        break;
      }
    }
    if (sfxListener == 0) return false;
    sfxLog = std::fopen(path.c_str(), "w");
    return sfxLog != nullptr;
  }
  ~Simulation() {
    if (sfxLog) std::fclose(sfxLog);
  }

  ServerGameState& game() { return *state; }
  std::vector<Bot>& allBots() { return bots; }
  uint64_t ticks() const { return tick; }
  uint64_t bytesSent() const { return outboundBytes; }
  uint64_t packetsSent() const { return outboundPackets; }
  const std::map<int, uint64_t>& bytesByType() const { return typeBytes; }

 private:
  std::shared_ptr<InMemoryChannel> channel;
  std::unique_ptr<NetworkServer> server;
  TiledMap map;
  std::unique_ptr<CollisionSystem> collision;
  std::unique_ptr<ServerGameState> state;
  std::vector<Bot> bots;
  std::unique_ptr<CrewBrain> brain;
  uint32_t humanId = 0;
  std::mt19937 rng;
  unsigned seedValue = 0;
  uint64_t tick = 0;
  bool godMode = false;
  bool fullSuits = false;
  uint64_t outboundBytes = 0;
  uint64_t outboundPackets = 0;
  std::map<int, uint64_t> typeBytes;
  std::FILE* sfxLog = nullptr;
  uint32_t sfxListener = 0;

  void logListener() {
    if (!sfxLog) return;
    auto it = state->getPlayers().find(sfxListener);
    if (it == state->getPlayers().end()) return;
    std::fprintf(sfxLog, "L %llu %u %.1f %.1f\n",
                 static_cast<unsigned long long>(tick), sfxListener,
                 it->second.x, it->second.y);
  }

  void drainOutbound() {
    // Nothing reads the "client" side; tally it for bandwidth numbers.
    while (channel->hasServerToClient()) {
      auto message = channel->popServerToClient();
      if (message.empty()) break;
      outboundBytes += message.size();
      outboundPackets++;
      typeBytes[message[0]] += message.size();
      if (sfxLog && message[0] == static_cast<uint8_t>(PacketType::GameEvent)) {
        GameEventPacket e =
            deserializeGameEvent(message.data(), message.size());
        std::fprintf(
            sfxLog, "E %llu %d %u %d %.1f %.1f %.1f %.1f %.2f %.2f %u %u %u\n",
            static_cast<unsigned long long>(tick), static_cast<int>(e.kind),
            e.sourceId, e.sourceIsEnemy ? 1 : 0, e.x, e.y, e.x2, e.y2, e.value,
            e.value2, e.param, e.param2, e.extraId);
      }
    }
  }

  // One tick along a walk: toward the next waypoint, the next once within
  // reach of it. No progress toward a waypoint for 3 s is stuck.
  static void steerWalk(Walk& w, const Player& me, ClientInputPacket& input) {
    constexpr float REACHED = 36.0f;
    constexpr int STUCK_TICKS = 180;
    if (me.isDead()) {
      w.done = true;
      return;
    }
    w.metres += std::hypot(me.x - w.lastX, me.y - w.lastY) / 55.0f;
    w.lastX = me.x;
    w.lastY = me.y;
    // A waypoint is passed when the hero is on it, or near it with the way
    // to the one after clear for its body: a corner cut short (a hero held
    // back, or shoved off the line) otherwise walks into the corner.
    auto passed = [&](size_t i) {
      const float d = std::hypot(w.pts[i].x - me.x, w.pts[i].y - me.y);
      if (d < 10.0f) return true;
      if (d >= REACHED) return false;
      if (i + 1 >= w.pts.size() || !w.body) return true;
      return Path::clearLine(me.x, me.y, w.pts[i + 1].x, w.pts[i + 1].y,
                             w.body);
    };
    while (w.next < w.pts.size() && passed(w.next)) {
      w.next++;
      w.best = 1e9f;
      w.stalled = 0;
    }
    input.buttons = 0;
    input.attackTargetId = 0;
    input.moveLeft = input.moveRight = input.moveUp = input.moveDown = false;
    if (w.next >= w.pts.size()) {
      w.done = true;
      input.moveX = input.moveY = 0;
      return;
    }
    if (w.hold) {
      // Waiting is not being stuck.
      w.best = 1e9f;
      w.stalled = 0;
      input.moveX = input.moveY = 0;
      return;
    }
    const float dx = w.pts[w.next].x - me.x, dy = w.pts[w.next].y - me.y;
    const float d = std::max(1.0f, std::hypot(dx, dy));
    // Caught on a corner: step sideways for a moment (alternate sides),
    // as a player wiggles free, then head on again.
    if (w.sidestepTicks > 0) {
      w.sidestepTicks--;
      const float side = (w.sidesteps % 2) ? 1.0f : -1.0f;
      input.moveX =
          MovementInput::toPacketAxis((dx / d * 0.3f - dy / d * side));
      input.moveY =
          MovementInput::toPacketAxis((dy / d * 0.3f + dx / d * side));
      return;
    }
    if (d < w.best - 1.0f) {
      w.best = d;
      w.stalled = 0;
    } else if (++w.stalled % 30 == 0 && w.stalled <= STUCK_TICKS) {
      w.sidesteps++;
      w.sidestepTicks = 15;
    } else if (w.stalled > STUCK_TICKS) {
      w.stuck = w.done = true;
      input.moveX = input.moveY = 0;
      return;
    }
    input.moveX = MovementInput::toPacketAxis(dx / d);
    input.moveY = MovementInput::toPacketAxis(dy / d);
  }

  void driveBot(Bot& bot) {
    auto& players = state->getPlayers();
    auto it = players.find(bot.id);
    if (it == players.end()) return;
    Player& me = it->second;
    MatchDirector& director = *state->getMatchDirector();
    Arena::MatchPhase phase = director.phase();
    const float dtMs = Config::Timing::TARGET_DELTA_MS;

    if (!bot.sentCharacter) {
      CharacterSelectedPacket pick;
      pick.characterId = bot.characterId;
      sendPacket(bot.id, serialize(pick));
      bot.sentCharacter = true;
      if (godMode) {
        DebugCommandPacket god;
        god.command = static_cast<uint8_t>(DebugCommandKind::ToggleGodMode);
        sendPacket(bot.id, serialize(god));
      }
    }

    // A new match empties suits, so hand them out once it is under way.
    if (fullSuits && !bot.gaveSuit && phase == Arena::MatchPhase::Round) {
      DebugCommandPacket give;
      give.command = static_cast<uint8_t>(DebugCommandKind::GiveInfusions);
      sendPacket(bot.id, serialize(give));
      bot.gaveSuit = true;
    }

    // --preset: the whole end state as the first round starts (straight
    // onto the server's player, like a debug command; sim only).
    if (bot.preset && !bot.presetDone && phase == Arena::MatchPhase::Round) {
      bot.presetDone = true;
      if (!CpuBuilds::presetEndState(me, CpuBuilds::build(bot.build))) {
        std::fprintf(stderr, "--preset %s: %s did not fit\n", bot.name.c_str(),
                     CpuBuilds::build(bot.build).name);
        std::exit(2);
      }
      me.health = me.maxHealth;
    }

    // Between fights: slot whatever was picked up, then ready up.
    if (bot.frozenSuit && phase != Arena::MatchPhase::Round &&
        phase != Arena::MatchPhase::BossFight) {
      bot.slotTimerMs -= dtMs;
      if (bot.slotTimerMs <= 0.0f && !me.ready) {
        bot.slotTimerMs = 300.0f;
        PlayerReadyPacket ready;
        sendPacket(bot.id, serialize(ready));
      }
    } else if (phase != Arena::MatchPhase::Round &&
               phase != Arena::MatchPhase::BossFight) {
      bot.slotTimerMs -= dtMs;
      if (bot.slotTimerMs <= 0.0f) {
        bot.slotTimerMs = 300.0f;
        // Toward the bot's build (H3, #123), one step at a time, through
        // the same packets a player's suit screen sends.
        bool slotted = false;
        const CpuBuilds::Action act = CpuBuilds::nextAction(
            me, CpuBuilds::build(bot.build), director.round());
        if (act.kind == CpuBuilds::Action::Kind::Slot) {
          InfusionSlotPacket slot;
          slot.genus = static_cast<uint8_t>(act.genus);
          slot.part = static_cast<uint8_t>(act.part);
          slot.grade = static_cast<uint8_t>(act.grade);
          slot.node = static_cast<uint8_t>(act.node);
          sendPacket(bot.id, serialize(slot));
          slotted = true;
        } else if (act.kind == CpuBuilds::Action::Kind::Combine) {
          InfusionCombinePacket combine;
          combine.genus = static_cast<uint8_t>(act.genus);
          combine.grade = static_cast<uint8_t>(act.grade);
          combine.targetPart = static_cast<uint8_t>(act.part);
          combine.otherPart = static_cast<uint8_t>(act.other);
          sendPacket(bot.id, serialize(combine));
          slotted = true;
        }
        if (!slotted && !me.ready) {
          PlayerReadyPacket ready;
          sendPacket(bot.id, serialize(ready));
        }
      }
    }

    auto input = bot.pilot.drive(
        me, players, state->getEnemySystem()->getEnemies(),
        director.buildState(), collision.get(), rng, dtMs, tick, bot.idle);
    if (auto w = walks.find(bot.id); w != walks.end() && !w->second.done) {
      steerWalk(w->second, me, input);
    }
    for (int slot = 0; slot < Arena::SLOT_COUNT; slot++) {
      uint8_t bit = static_cast<uint8_t>(1u << slot);
      if ((input.buttons & bit) && !(me.buttons & bit))
        bot.abilityCasts[slot]++;
    }
    // An auto-attack has no press: count the swings (its cooldown starting).
    if (Arena::hasAutoAttack(me.characterId)) {
      if (me.cooldownMs[0] > bot.lastAttackCooldownMs) bot.abilityCasts[0]++;
      bot.lastAttackCooldownMs = me.cooldownMs[0];
    }
    sendPacket(bot.id, serialize(input));
    for (const TerminalKeyPacket& key : bot.pilot.terminalKeys()) {
      sendPacket(bot.id, serialize(key));
    }
    if (bot.pilot.interactRequest() != 0) {
      ObjectiveInteractPacket interact;
      interact.objectiveId = bot.pilot.interactRequest();
      sendPacket(bot.id, serialize(interact));
    }
  }
};

const char* phaseName(Arena::MatchPhase phase) {
  switch (phase) {
    case Arena::MatchPhase::Lobby:
      return "Lobby";
    case Arena::MatchPhase::Intro:
      return "Intro";
    case Arena::MatchPhase::Round:
      return "Round";
    case Arena::MatchPhase::Intermission:
      return "Intermission";
    case Arena::MatchPhase::BossFight:
      return "BossFight";
    case Arena::MatchPhase::Victory:
      return "Victory";
    case Arena::MatchPhase::Defeat:
      return "Defeat";
  }
  return "?";
}

// What one run measured (issue #113). Times are game seconds.
struct HeroStats {
  std::string name;
  const char* archetype = "?";
  Arena::Archetype role = Arena::Archetype::Defender;  // for the rating
  float underHalfSec = 0.0f;  // alive, in a fight, below half health
  int downs = 0;
  // Health lost, sampled every tick: every source counts (hits, damage
  // over time, going down), shields do not.
  float hpLost = 0.0f;
  float lastHealth = -1.0f;
  // The same loss, by cause (HealthLedger), plus "unexplained": any tick
  // whose health drop the ledger did not cover.
  std::map<std::string, float> lossBy;
  float healingGiven = 0.0f;  // to other heroes
  float selfHealing = 0.0f;
  float damageDealt = 0.0f;     // to every enemy, after armour
  float questionDamage = 0.0f;  // dealt to the trial kind (--juggernaut...)
  // Scoring (#120): end-of-match score, the part that was setup credit,
  // and plays made (with how many enemies they caught in all).
  int score = 0;
  float setupPoints = 0.0f;
  float setupDamage = 0.0f;
  // Damage prevented: points (saves included), enemy damage kept off
  // crewmates by how, kept off yourself, points the cap held back, saves.
  float preventedPoints = 0.0f;
  float prevented[static_cast<int>(AbilitySystem::Prevent::Count)] = {};
  float preventedSelf = 0.0f;
  float preventedCapped = 0.0f;
  int saves = 0;
  int plays = 0;
  int playCaught = 0;
  // H3 (#123): the build the hero worked toward and how far it got.
  int build = 0;
  float buildDone = 0.0f;
  bool ascended = false;  // an Exalted slotted
  int items = 0;          // Raw infusions owned at the end (pack + suit)
  // Dealt to each enemy question (F6), by Arena::QUESTIONS index.
  float questionKindDamage[Arena::QUESTION_COUNT] = {};
};

// --juggernaut / --behemoth: how each one went.
struct JuggernautTrial {
  uint32_t id = 0;
  float spawnedAt = 0.0f;  // game seconds
  float lowest = 1.0f;     // lowest health fraction it reached
  bool killed = false;
  bool done = false;
  float lifeSec = 0.0f;            // until killed, or until the round took it
  float shipDamageAtSpawn = 0.0f;  // the kind's ship damage tally then
  float shipDamage = 0.0f;         // it did to the ship, after hull armour
  float heldSec = 0.0f;            // Behemoth: time a blocker held it
  // Channeler: its rallies.
  int casts = 0, interrupted = 0, completed = 0;
  // Warden: prisoners freed, and seconds from spawn until exposed (<0 =
  // never).
  int freed = 0;
  float exposedSec = -1.0f;
  // Diver: leaps begun and landed, heroes it put down, damage it dealt.
  int dives = 0, landed = 0, downed = 0;
  float mauled = 0.0f;
  // H4 (#126): heroes a Bruiser put down; how a Hex totem ended and the
  // hero-seconds spent under its hex; a Burner quenched, and its fire's
  // damage to the crew.
  int bruiserDowns = 0;
  int bruiserGrabs = 0, bruiserGrabsBroken = 0, bruiserSlams = 0;
  Enemy::HexEnd hexEnd = Enemy::HexEnd::None;
  float hexedSec = 0.0f;
  bool quenched = false;
  float burned = 0.0f;
  // F6: which question, and whether it came with a ship raid.
  Arena::EnemyKind kind = Arena::EnemyKind::Count;
  bool raid = false;
};

struct RunStats {
  Arena::MatchPhase result = Arena::MatchPhase::Lobby;
  float seconds = 0.0f;
  float combatSec = 0.0f;            // rounds and the boss fight
  float deadSec = 0.0f;              // of that, no enemy near any living hero
  int prowlerPacks = 0;              // H4 gap fillers the director sent
  int prowlerBehemoths = 0;          // of which brought the Behemoth
  float shipDamage = 0.0f;           // every kind, after SHIP_DAMAGE_SCALE
  float crewDamageQuestions = 0.0f;  // dealt to the crew by questions
  // HealthLedger entries waiting for the next combat tick, and what the
  // committed ones add up to by enemy kind (hits only).
  struct Loss {
    uint32_t playerId;
    std::string bucket;
    std::string kind;
    float amount;
  };
  std::vector<Loss> pendingLoss;
  std::map<std::string, float> lossByKind;
  // Per hero and DoT type: who added the stacks on them now (labels from
  // dotSourceLabel), so each tick can be split between them.
  std::map<std::pair<uint32_t, int>, std::map<std::string, float>> dotMix;
  int ambiguousDotSources = 0;    // an id that is both a hero's and an enemy's
  float crewDamageOthers = 0.0f;  // ... and by every other enemy
  // Threat (issue #106), in enemy-seconds: enemies fighting a hero after
  // being hit, how much of that on whoever hit them hardest lately, and of
  // the rest, how much on a Defender (who makes 1.5x threat).
  float threatSec = 0.0f, onHardestSec = 0.0f, onDefenderSec = 0.0f;
  std::vector<HeroStats> heroes;
  std::vector<JuggernautTrial> juggernauts;
  float nextJuggernautAt = -1.0f;  // game seconds; <0 = none queued
  int juggernautRound = 0;
  // F6 (#119): every enemy question the director mixed in, and the ship
  // damage each kind did over the match (after hull armour).
  std::vector<JuggernautTrial> questions;
  std::set<uint32_t> seenQuestions;
  float questionShipDamage[Arena::QUESTION_COUNT] = {};
};

int questionIndex(Arena::EnemyKind kind) {
  for (int i = 0; i < Arena::QUESTION_COUNT; i++) {
    if (Arena::QUESTIONS[i].kind == kind) return i;
  }
  return -1;
}

// "Near" for dead time: about half a screen.
constexpr float DEAD_TIME_RANGE = 600.0f;

struct Options {
  std::string botList = "Suds,Gravon,Isaac,Zephyr";
  // --instance --walk: the crew walks from the crash site to each pull and
  // on into the last boss room, instead of being set down at each pull.
  bool walk = false;
  std::string mapPath = "assets/maps/arena.tmx";
  std::string expect;
  bool god = false;
  bool suits = false;
  bool quiet = false;
  bool partyHealing = true;
  float preventedShare = Arena::Tuning::PREVENTED_SHARE;
  float controlShare = Arena::Tuning::CONTROL_SHARE;
  int saveScore = Arena::Tuning::SAVE_SCORE;
  bool roamingPacks = false;
  bool prowlers = true;
  float enemyDamage = 1.0f;
  float questionDamageMult = Arena::Tuning::QUESTION_DAMAGE_MULT;
  EnemySystem::WoundRules wound;  // enemy Wound rules (issue #126)
  int rounds = 0;
  std::map<std::string, int> pilotSkills;
  bool batch = false;        // --seeds: only the table is printed
  bool juggernaut = false;   // --juggernaut or --behemoth: trials of trialKind
  bool noQuestions = false;  // --no-questions: no F6 questions (baseline)
  Arena::EnemyKind trialKind = Arena::EnemyKind::VenoxaridJuggernaut;
  std::string idle;
  std::map<std::string, int> presets;  // --preset Name=Build (G5, #127)
  std::set<std::string> bare;          // --bare Name
  int matches = 1;
  float minutes = 20.0f;
  bool brain = false;        // --brain: CPU bots on the crew brain
  bool legacyArena = false;  // --legacy-arena: the old arena match
  bool botsSet = false;      // --bots was given
  bool brainSet = false;     // --brain or --no-brain was given
  std::string human;         // --human Name: stands in for the player
  std::string snapshot;      // --snapshot DIR: top-down SVGs of pack trials
  bool camp = false;         // --camp: trial packs wait as a camp, further out
  std::string metrics;       // --metrics FILE: the instance run's metrics, JSON
  std::string sfxLog;        // --sfx-log FILE: game events for tools/sfx_audit
  std::string sfxListener;   // --sfx-listener Name (default: first bot)
  // A tick slower than this (ms of wall time) is reported on stderr.
  double slowTickMs = 250.0;
};

// --human / --brain on a simulation whose bots are all added.
bool applyCrewOptions(Simulation& sim, const Options& opts) {
  if (!opts.human.empty() && !sim.setHuman(opts.human)) {
    std::fprintf(stderr, "--human %s: no such bot\n", opts.human.c_str());
    return false;
  }
  if (opts.brain) sim.enableBrain();
  return true;
}

}  // namespace

void sampleTick(Simulation& sim, Arena::MatchPhase phase, RunStats& out) {
  const float dt = 1.0f / 60.0f;
  auto& bots = sim.allBots();
  if (out.heroes.size() < bots.size()) out.heroes.resize(bots.size());
  if (phase != Arena::MatchPhase::Round &&
      phase != Arena::MatchPhase::BossFight) {
    return;
  }
  out.combatSec += dt;
  // Committed hero by hero in the loop below; whatever is left (a player
  // who is not a bot) goes with it.
  struct ClearPending {
    std::vector<RunStats::Loss>& pending;
    ~ClearPending() { pending.clear(); }
  } clearPending{out.pendingLoss};
  bool anyNear = false;
  const auto& enemies = sim.game().getEnemySystem()->getEnemies();
  for (const Bot& bot : bots) {
    const auto& players = sim.game().getPlayers();
    auto it = players.find(bot.id);
    if (it == players.end()) continue;
    const Player& hero = it->second;
    HeroStats& stats = out.heroes[bot.id - 1];
    float ledgered = 0.0f;
    for (const RunStats::Loss& loss : out.pendingLoss) {
      if (loss.playerId != bot.id) continue;
      ledgered += loss.amount;
      stats.lossBy[loss.bucket] += loss.amount;
      if (!loss.kind.empty()) out.lossByKind[loss.kind] += loss.amount;
    }
    if (stats.lastHealth >= 0.0f && hero.health < stats.lastHealth) {
      const float drop = stats.lastHealth - hero.health;
      stats.hpLost += drop;
      if (drop > ledgered + 0.01f)
        stats.lossBy["unexplained"] += drop - ledgered;
    }
    stats.lastHealth = hero.health;
    if (!hero.isAlive() || hero.characterId == 0) continue;
    if (hero.health < hero.maxHealth * 0.5f) {
      out.heroes[bot.id - 1].underHalfSec += dt;
    }
    if (anyNear) continue;
    for (const auto& [id, enemy] : enemies) {
      if (enemy.state == EnemyState::Dead || Arena::isCivilian(enemy.type)) {
        continue;
      }
      if (Orders::distance(hero.x, hero.y, enemy.x, enemy.y) <=
          DEAD_TIME_RANGE) {
        anyNear = true;
        break;
      }
    }
  }
  if (!anyNear) out.deadSec += dt;

  const auto& players = sim.game().getPlayers();
  for (const auto& [id, enemy] : enemies) {
    // The Behemoth marches on the ship and fights whoever blocks it: it
    // has no use for threat.
    if (enemy.state == EnemyState::Dead || enemy.targetPlayerId == 0 ||
        enemy.type == Arena::EnemyKind::VenoxaridBehemoth) {
      continue;
    }
    uint32_t hardest = 0;
    float most = 0.5f;
    for (const Enemy::ThreatEntry& t : enemy.threatTable) {
      if (t.playerId != 0 && t.hitBy > most) {
        most = t.hitBy;
        hardest = t.playerId;
      }
    }
    if (hardest == 0) continue;
    out.threatSec += dt;
    if (enemy.targetPlayerId == hardest) {
      out.onHardestSec += dt;
      continue;
    }
    auto p = players.find(enemy.targetPlayerId);
    const Arena::KitInfo* kit =
        p == players.end() ? nullptr : Arena::kitInfo(p->second.characterId);
    if (kit && kit->archetype == Arena::Archetype::Defender) {
      out.onDefenderSec += dt;
    }
  }
}

// F6 (#119): follow every enemy question the director mixes into raids
// and stray packs, from its spawn to its death or the end of its round.
void questionTick(Simulation& sim, RunStats& out) {
  const float now = sim.ticks() / 60.0f;
  EnemySystem& enemies = *sim.game().getEnemySystem();
  for (const auto& [id, e] : enemies.getEnemies()) {
    if (!Arena::questionFor(e.type) || e.state == EnemyState::Dead) continue;
    if (!out.seenQuestions.insert(id).second) continue;
    JuggernautTrial t;
    t.id = id;
    t.kind = e.type;
    t.raid = e.fromRaid;
    t.spawnedAt = now;
    out.questions.push_back(t);
  }
  for (JuggernautTrial& t : out.questions) {
    if (t.done) continue;
    Enemy* e = enemies.find(t.id);
    t.lifeSec = now - t.spawnedAt;
    if (!e) {
      t.done = true;
      continue;
    }
    t.heldSec = e->heldTotalMs / 1000.0f;
    t.freed = e->prisonersFreed;
    if (e->exposedAtMs >= 0.0f && t.exposedSec < 0.0f) {
      t.exposedSec = now - t.spawnedAt;
    }
    t.dives = e->divesStarted;
    t.landed = e->divesLanded;
    t.downed = e->victimsDowned;
    t.mauled = e->mauled;
    t.casts = e->castsStarted;
    t.interrupted = e->castsInterrupted;
    t.completed = e->castsCompleted;
    t.bruiserDowns = e->bruiserDowns;
    t.bruiserGrabs = e->bruiserGrabs;
    t.bruiserGrabsBroken = e->bruiserGrabsBroken;
    t.bruiserSlams = e->bruiserSlams;
    t.hexEnd = e->hexEnd;
    t.hexedSec = e->hexedMs / 1000.0f;
    t.quenched = e->quenched;
    t.burned = e->burned;
    if (e->state == EnemyState::Dead) {
      t.done = true;
      t.killed = true;
      t.lowest = 0.0f;
      continue;
    }
    t.lowest = std::min(t.lowest, e->health / e->maxHealth);
  }
  for (int i = 0; i < Arena::QUESTION_COUNT; i++) {
    out.questionShipDamage[i] = enemies.shipDamageBy(Arena::QUESTIONS[i].kind) *
                                Arena::Tuning::SHIP_DAMAGE_SCALE;
  }
  out.shipDamage = 0.0f;
  for (int k = 0; k < static_cast<int>(Arena::EnemyKind::Count); k++)
    out.shipDamage += enemies.shipDamageBy(static_cast<Arena::EnemyKind>(k)) *
                      Arena::Tuning::SHIP_DAMAGE_SCALE;
  out.crewDamageQuestions = out.crewDamageOthers = 0.0f;
  const AbilitySystem& abilities = *sim.game().getAbilitySystem();
  for (int k = 0; k < static_cast<int>(Arena::EnemyKind::Count); k++) {
    const auto kind = static_cast<Arena::EnemyKind>(k);
    (Arena::questionFor(kind) ? out.crewDamageQuestions
                              : out.crewDamageOthers) +=
        abilities.crewDamageBy(kind);
  }
}

// Where the crew's health went (#126 follow-up), per run: every bucket of
// the HealthLedger, by hero. "unexplained" is health that left on a tick
// the ledger did not cover; it should stay near zero.
void printLossBreakdown(const std::vector<RunStats>& runs) {
  if (runs.empty()) return;
  const float n = static_cast<float>(runs.size());
  std::vector<std::string> heroes;
  std::map<std::string, std::map<std::string, float>> byBucket;
  std::map<std::string, float> bucketTotal, heroTotal, kinds;
  float sampled = 0.0f;
  int ambiguous = 0;
  for (const RunStats& r : runs) {
    for (const HeroStats& h : r.heroes) {
      if (std::find(heroes.begin(), heroes.end(), h.name) == heroes.end()) {
        heroes.push_back(h.name);
      }
      sampled += h.hpLost;
      for (const auto& [bucket, v] : h.lossBy) {
        byBucket[bucket][h.name] += v;
        bucketTotal[bucket] += v;
        heroTotal[h.name] += v;
      }
    }
    for (const auto& [k, v] : r.lossByKind) kinds[k] += v;
    ambiguous += r.ambiguousDotSources;
  }
  float total = 0.0f;
  for (const auto& [b, v] : bucketTotal) total += v;
  std::vector<std::pair<float, std::string>> order;
  for (const auto& [b, v] : bucketTotal) order.push_back({v, b});
  std::sort(order.rbegin(), order.rend());
  std::printf(
      "Health lost by cause, per run (%.0f in all; %.0f net of "
      "same-tick healing, as 'hp lost' counts it):\n",
      total / n, sampled / n);
  std::printf("  %-34s %7s %5s", "cause", "crew", "%");
  for (const std::string& h : heroes) std::printf(" %9.9s", h.c_str());
  std::printf("\n");
  for (const auto& [v, b] : order) {
    std::printf("  %-34.34s %7.0f %4.1f%%", b.c_str(), v / n,
                total > 0.0f ? 100.0f * v / total : 0.0f);
    for (const std::string& h : heroes) {
      auto it = byBucket[b].find(h);
      std::printf(" %9.0f", it == byBucket[b].end() ? 0.0f : it->second / n);
    }
    std::printf("\n");
  }
  std::printf("  %-34s %7.0f %5s", "total", total / n, "");
  for (const std::string& h : heroes) std::printf(" %9.0f", heroTotal[h] / n);
  std::printf("\n");
  std::vector<std::pair<float, std::string>> kindOrder;
  for (const auto& [k, v] : kinds) kindOrder.push_back({v, k});
  std::sort(kindOrder.rbegin(), kindOrder.rend());
  std::printf("  enemy kinds behind it (hits, hazards, their DoT):");
  for (size_t i = 0; i < kindOrder.size() && i < 8; i++) {
    std::printf("%s %s %.0f", i ? "," : "", kindOrder[i].second.c_str(),
                kindOrder[i].first / n);
  }
  std::printf("\n");
  if (ambiguous > 0) {
    std::printf(
        "  (%d DoT ticks came from an id that is both a hero's and "
        "an enemy's; counted as a crewmate's)\n",
        ambiguous);
  }
}

// F6: which questions appeared, and how the crew answered each.
void printQuestions(const std::vector<RunStats>& runs) {
  const float n = static_cast<float>(runs.size());
  std::printf("\nEnemy questions (F6), per match:\n");
  for (int qi = 0; qi < Arena::QUESTION_COUNT; qi++) {
    const Arena::QuestionDef& q = Arena::QUESTIONS[qi];
    int seen = 0, raids = 0, killed = 0, casts = 0, interrupted = 0,
        completed = 0;
    float killTime = 0.0f, held = 0.0f, shipDamage = 0.0f;
    std::map<std::string, float> byArchetype;
    float dealt = 0.0f;
    for (const RunStats& r : runs) {
      shipDamage += r.questionShipDamage[qi];
      for (const HeroStats& h : r.heroes) {
        byArchetype[h.archetype] += h.questionKindDamage[qi];
        dealt += h.questionKindDamage[qi];
      }
      for (const JuggernautTrial& t : r.questions) {
        if (t.kind != q.kind) continue;
        seen++;
        raids += t.raid;
        held += t.heldSec;
        casts += t.casts;
        interrupted += t.interrupted;
        completed += t.completed;
        if (t.killed) {
          killed++;
          killTime += t.lifeSec;
        }
      }
    }
    std::printf("  %-21s (%s's): %.1f per match (%d with raids), %d%% killed",
                Arena::enemyDef(q.kind).name,
                Arena::archetypeName(q.answeredBy), seen / n, raids,
                seen ? static_cast<int>(100.0f * killed / seen) : 0);
    if (killed) std::printf(" in %.0f s", killTime / killed);
    std::printf("\n");
    if (seen == 0) continue;
    std::printf("      %.0f ship damage per match", shipDamage / n);
    if (q.kind == Arena::EnemyKind::VenoxaridBehemoth) {
      std::printf(", held %.1f s each", held / seen);
    }
    std::printf("\n");
    if (q.kind == Arena::EnemyKind::VenoxaridDiver) {
      int downed = 0;
      for (const RunStats& r : runs) {
        for (const JuggernautTrial& t : r.questions) {
          if (t.kind == q.kind) downed += t.downed;
        }
      }
      std::printf("      caught %d of %d; it downed %.2f heroes per match\n",
                  killed, seen, downed / n);
    }
    if (q.kind == Arena::EnemyKind::VenoxaridBruiser) {
      int downs = 0, grabs = 0, broken = 0, slams = 0;
      for (const RunStats& r : runs) {
        for (const JuggernautTrial& t : r.questions) {
          if (t.kind != q.kind) continue;
          downs += t.bruiserDowns;
          grabs += t.bruiserGrabs;
          broken += t.bruiserGrabsBroken;
          slams += t.bruiserSlams;
        }
      }
      std::printf(
          "      it downed %.2f heroes per match; grabs %d "
          "(broken %d, slammed %d)\n",
          downs / n, grabs, broken, slams);
    }
    if (q.kind == Arena::EnemyKind::VenoxaridHexTotem) {
      int ends[4] = {0, 0, 0, 0};
      float hexed = 0.0f;
      for (const RunStats& r : runs) {
        for (const JuggernautTrial& t : r.questions) {
          if (t.kind != q.kind) continue;
          ends[static_cast<int>(t.hexEnd)]++;
          hexed += t.hexedSec;
        }
      }
      std::printf(
          "      cleansed %d, purified %d, broken %d, outlived its "
          "round %d; %.1f hero-seconds hexed each\n",
          ends[1], ends[2], ends[3], ends[0], hexed / seen);
    }
    if (q.kind == Arena::EnemyKind::MagnarokBurner) {
      int quenched = 0;
      float burned = 0.0f;
      for (const RunStats& r : runs) {
        for (const JuggernautTrial& t : r.questions) {
          if (t.kind != q.kind) continue;
          quenched += t.quenched;
          burned += t.burned;
        }
      }
      std::printf(
          "      quenched %d of %d; its fire did %.0f to the crew "
          "per match\n",
          quenched, seen, burned / n);
    }
    if (q.kind == Arena::EnemyKind::VenoxaridChanneler && casts > 0) {
      std::printf("      rallies: %d begun, %d%% interrupted, %d%% finished\n",
                  casts, static_cast<int>(100.0f * interrupted / casts),
                  static_cast<int>(100.0f * completed / casts));
    }
    if (dealt > 0.0f) {
      std::printf("      damage to it:");
      for (const auto& [arch, d] : byArchetype) {
        std::printf(" %s %.0f%%", arch.c_str(), 100.0f * d / dealt);
      }
      std::printf("\n");
    }
  }
}

// --juggernaut: one near the ship a few seconds into each round, the next
// 6 s after a kill; follow each to its death or the end of its round.
void juggernautTick(Simulation& sim, Arena::MatchPhase phase,
                    Arena::EnemyKind kind, RunStats& out) {
  const float now = sim.ticks() / 60.0f;
  EnemySystem& enemies = *sim.game().getEnemySystem();
  bool live = false;
  for (JuggernautTrial& t : out.juggernauts) {
    if (t.done) continue;
    Enemy* e = enemies.find(t.id);
    t.lifeSec = now - t.spawnedAt;
    t.shipDamage = (enemies.shipDamageBy(kind) - t.shipDamageAtSpawn) *
                   Arena::Tuning::SHIP_DAMAGE_SCALE;
    if (e) {
      t.freed = e->prisonersFreed;
      if (e->exposedAtMs >= 0.0f && t.exposedSec < 0.0f) {
        t.exposedSec = now - t.spawnedAt;
      }
      t.dives = e->divesStarted;
      t.landed = e->divesLanded;
      t.downed = e->victimsDowned;
      t.mauled = e->mauled;
      t.heldSec = e->heldTotalMs / 1000.0f;
      t.casts = e->castsStarted;
      t.interrupted = e->castsInterrupted;
      t.completed = e->castsCompleted;
    }
    if (!e) {
      t.done = true;  // the round ended and took it
      continue;
    }
    if (e->state == EnemyState::Dead) {
      t.done = true;
      t.killed = true;
      t.lowest = 0.0f;
      out.nextJuggernautAt = now + 6.0f;
      continue;
    }
    t.lowest = std::min(t.lowest, e->health / e->maxHealth);
    live = true;
  }
  if (phase != Arena::MatchPhase::Round) return;
  MatchDirector& director = *sim.game().getMatchDirector();
  if (director.round() != out.juggernautRound) {
    out.juggernautRound = director.round();
    out.nextJuggernautAt = now + 3.0f;
  }
  if (live || out.nextJuggernautAt < 0.0f || now < out.nextJuggernautAt) {
    return;
  }
  out.nextJuggernautAt = -1.0f;
  JuggernautTrial t;
  // A Juggernaut waits near the ship; a Behemoth starts a long walk out.
  float away = kind == Arena::EnemyKind::VenoxaridBehemoth ? 900.0f : 320.0f;
  // A Behemoth comes from a different side each time, from the four whose
  // lane is clear both for it and for a bot leaving the ship on the arena
  // map (neither has pathfinding; from the west the bots stay stuck in
  // the hull).
  bool behemoth = kind == Arena::EnemyKind::VenoxaridBehemoth;
  bool channeler = kind == Arena::EnemyKind::VenoxaridChanneler;
  if (channeler) away = 500.0f;
  static const float LANES[4] = {0.0f, 0.785f, 2.356f, -0.785f};
  float lane = LANES[out.juggernauts.size() % 4];
  bool diver = kind == Arena::EnemyKind::VenoxaridDiver;
  bool warden = kind == Arena::EnemyKind::VenoxaridWarden;
  if (diver) away = 900.0f;
  if (warden) away = 500.0f;
  bool laned = behemoth || channeler || diver || warden;
  float x = sim.game().getShipX() + (laned ? std::cos(lane) * away : 0.0f);
  float y = sim.game().getShipY() + (laned ? std::sin(lane) * away : away);
  sim.game().getAbilitySystem()->clampToWorld(x, y);
  {
    EnemySystem::SpawnOptions options;
    options.prisoners = 3;
    t.id = enemies.spawn(kind, x, y, options);
  }
  if (channeler) {
    // Its pack stands between it and the ship.
    for (int i = 0; i < 4; i++) {
      float side = (i - 1.5f) * 50.0f;
      float gx = x - std::cos(lane) * 90.0f - std::sin(lane) * side;
      float gy = y - std::sin(lane) * 90.0f + std::cos(lane) * side;
      sim.game().getAbilitySystem()->clampToWorld(gx, gy);
      enemies.spawn(Arena::EnemyKind::VenoxaridGrunt, gx, gy);
    }
  }
  t.spawnedAt = now;
  t.shipDamageAtSpawn = enemies.shipDamageBy(kind);
  out.juggernauts.push_back(t);
}

void printJuggernauts(const std::vector<RunStats>& runs,
                      Arena::EnemyKind kind) {
  int spawned = 0, killed = 0;
  std::map<std::string, float> dealt;
  float totalDealt = 0.0f;
  for (const RunStats& r : runs) {
    for (const HeroStats& h : r.heroes) {
      dealt[h.name] += h.questionDamage;
      totalDealt += h.questionDamage;
    }
  }
  bool behemoth = kind == Arena::EnemyKind::VenoxaridBehemoth;
  bool channeler = kind == Arena::EnemyKind::VenoxaridChanneler;
  bool diver = kind == Arena::EnemyKind::VenoxaridDiver;
  bool warden = kind == Arena::EnemyKind::VenoxaridWarden;
  const char* plural = behemoth    ? "Behemoths"
                       : diver     ? "Divers"
                       : warden    ? "Wardens"
                       : channeler ? "Channelers"
                                   : "Juggernauts";
  float killTime = 0.0f, survivorLowest = 0.0f;
  float shipDamage = 0.0f, held = 0.0f;
  int casts = 0, interrupted = 0, completed = 0;
  int dives = 0, landed = 0, downed = 0, freed = 0, exposed = 0;
  float mauled = 0.0f, exposedSec = 0.0f;
  for (const RunStats& r : runs) {
    for (const JuggernautTrial& t : r.juggernauts) {
      spawned++;
      freed += t.freed;
      if (t.exposedSec >= 0.0f) {
        exposed++;
        exposedSec += t.exposedSec;
      }
      dives += t.dives;
      landed += t.landed;
      downed += t.downed;
      mauled += t.mauled;
      casts += t.casts;
      interrupted += t.interrupted;
      completed += t.completed;
      shipDamage += t.shipDamage;
      held += t.heldSec;
      if (t.killed) {
        killed++;
        killTime += t.lifeSec;
      } else {
        survivorLowest += t.lowest;
      }
    }
  }
  if (spawned == 0) return;
  std::printf("%s: %d spawned, %d killed (%.0f%%)", plural, spawned, killed,
              100.0f * killed / spawned);
  if (killed > 0) std::printf(", %.1f s to kill on average", killTime / killed);
  if (spawned > killed) {
    std::printf(", survivors got down to %.0f%% health on average",
                100.0f * survivorLowest / (spawned - killed));
  }
  std::printf("\n");
  if (behemoth) {
    std::printf(
        "  each did %.0f ship damage on average (hull %.0f at tier 0) "
        "and was held %.1f s\n",
        shipDamage / spawned, Arena::Tuning::SHIP_TIER_MAX_HEALTH[0],
        held / spawned);
  }
  if (warden) {
    std::printf("  %d prisoners freed (%.1f per Warden); %d of %d exposed",
                freed, static_cast<float>(freed) / spawned, exposed, spawned);
    if (exposed) std::printf(", %.1f s after it came", exposedSec / exposed);
    std::printf("\n");
  }
  if (diver) {
    std::printf(
        "  caught %d of %zu; leaps: %d begun, %d landed; it downed %d "
        "heroes (%.2f per match) and dealt %.0f damage per match\n",
        killed, static_cast<size_t>(spawned), dives, landed, downed,
        static_cast<float>(downed) / runs.size(), mauled / runs.size());
  }
  if (channeler && casts > 0) {
    int other = casts - interrupted - completed;
    std::printf(
        "  rallies: %d begun, %d interrupted (%.0f%%), %d finished "
        "(%.0f%%), %d cut short by its death or the round\n",
        casts, interrupted, 100.0f * interrupted / casts, completed,
        100.0f * completed / casts, other);
  }
  if (totalDealt > 0.0f) {
    std::printf("  damage to %s:", plural);
    for (const auto& [name, d] : dealt) {
      std::printf(" %s %.0f%%", name.c_str(), 100.0f * d / totalDealt);
    }
    std::printf("\n");
  }
}

// Setup credit and plays (#120): does a Playmaker's score show their
// plays? Score, the setup part of it, plays made, and how often each hero
// had the top score.
void printScoring(const std::vector<RunStats>& runs) {
  const size_t n = runs.size();
  assert(n > 0);
  const size_t heroCount = runs[0].heroes.size();
  // The top of a match is the best rating (score against par for the role).
  auto rating = [](const HeroStats& s) {
    return Arena::ratingPercent(s.role, s.score);
  };
  std::vector<int> topCount(heroCount, 0);
  for (const RunStats& r : runs) {
    size_t best = 0;
    for (size_t h = 1; h < r.heroes.size(); h++) {
      if (rating(r.heroes[h]) > rating(r.heroes[best])) best = h;
    }
    topCount[best]++;
  }
  std::printf(
      "\nScoring, mean per match (top = best rating; setup = crew damage on "
      "enemies you "
      "controlled or moved):\n");
  std::printf("%-11s %-9s %7s %6s %7s %7s %10s %6s %8s %7s %6s %6s %5s\n",
              "hero", "role", "score", "+/-se", "setup", "setup%", "setup dmg",
              "plays", "caught", "prevent", "prev%", "saves", "top");
  std::vector<float> ratingPct(heroCount, 0.0f);
  for (size_t h = 0; h < heroCount; h++) {
    float score = 0, setup = 0, setupDamage = 0, prevent = 0;
    double scoreSum = 0.0, scoreSq = 0.0;
    int plays = 0, caught = 0, saves = 0;
    for (const RunStats& r : runs) {
      const HeroStats& s = r.heroes[h];
      score += s.score;
      scoreSum += s.score;
      scoreSq += static_cast<double>(s.score) * s.score;
      setup += s.setupPoints;
      setupDamage += s.setupDamage;
      plays += s.plays;
      caught += s.playCaught;
      prevent += s.preventedPoints;
      saves += s.saves;
    }
    const HeroStats& first = runs[0].heroes[h];
    double ratingSum = 0.0;
    for (const RunStats& r : runs) ratingSum += rating(r.heroes[h]);
    ratingPct[h] = static_cast<float>(ratingSum / static_cast<double>(n));
    // Standard error of the mean score, to tell a build from seed noise.
    const double meanD = scoreSum / static_cast<double>(n);
    const double var = n > 1 ? std::max(0.0, (scoreSq - n * meanD * meanD) /
                                                 static_cast<double>(n - 1))
                             : 0.0;
    const float mean = static_cast<float>(meanD);
    const float se =
        static_cast<float>(std::sqrt(var / static_cast<double>(n)));
    std::printf(
        "%-11s %-9s %7.0f %6.0f %7.0f %6.1f%% %10.0f %6.2f %8.1f %7.0f %5.1f%% "
        "%6.2f %4d/%zu   rating %4.0f%%\n",
        first.name.c_str(), first.archetype, mean, se, setup / n,
        score > 0.0f ? 100.0f * setup / score : 0.0f, setupDamage / n,
        static_cast<float>(plays) / n,
        plays > 0 ? static_cast<float>(caught) / plays : 0.0f, prevent / n,
        score > 0.0f ? 100.0f * prevent / score : 0.0f,
        static_cast<float>(saves) / n, topCount[h], n, ratingPct[h]);
  }
  // Damage prevented, by how (enemy damage kept off crewmates, per match).
  static const char* kinds[] = {
      "guard", "fortified", "shield", "intercept", "share", "cleanse",  "taunt",
      "kite",  "stun",      "root",   "slow",      "shove", "interrupt"};
  static_assert(sizeof(kinds) / sizeof(kinds[0]) ==
                static_cast<size_t>(AbilitySystem::Prevent::Count));
  std::printf(
      "\nDamage prevented, HP per match (kept off crewmates by how; "
      "self = off yourself; capped = points the cap held back):\n");
  std::printf("%-11s", "hero");
  for (const char* k : kinds) std::printf(" %9s", k);
  std::printf(" %9s %8s\n", "self", "capped");
  for (size_t h = 0; h < heroCount; h++) {
    float by[static_cast<int>(AbilitySystem::Prevent::Count)] = {};
    float self = 0.0f, capped = 0.0f;
    for (const RunStats& r : runs) {
      const HeroStats& s = r.heroes[h];
      for (int k = 0; k < static_cast<int>(AbilitySystem::Prevent::Count); k++)
        by[k] += s.prevented[k];
      self += s.preventedSelf;
      capped += s.preventedCapped;
    }
    std::printf("%-11s", runs[0].heroes[h].name.c_str());
    for (float v : by) std::printf(" %9.0f", v / n);
    std::printf(" %9.0f %8.1f\n", self / n, capped / n);
  }
  // Top score by archetype (the role each hero played), raw and by rating,
  // and the raw mean per role (what Tuning::ROLE_PAR is calibrated from:
  // ROLEMEAN role sum-of-scores count, to pool across batches).
  for (int byRating = 0; byRating < 2; byRating++) {
    std::map<std::string, int> topRole;
    for (const RunStats& r : runs) {
      size_t best = 0;
      auto value = [&](const HeroStats& s) {
        return byRating ? Arena::ratingPercent(s.role, s.score) : s.score;
      };
      for (size_t h = 1; h < r.heroes.size(); h++) {
        if (value(r.heroes[h]) > value(r.heroes[best])) best = h;
      }
      topRole[r.heroes[best].archetype]++;
    }
    std::printf(byRating ? "Top rating by role:" : "Top score by role:");
    for (const char* role : {"Defender", "Striker", "Winger", "Playmaker"}) {
      std::printf(" %s %d", role, topRole[role]);
    }
    std::printf(" (of %zu)\n", n);
  }
  {
    // One line per hero per match, for calibrating Tuning::ROLE_PAR offline.
    for (size_t k = 0; k < runs.size(); k++) {
      for (const HeroStats& s : runs[k].heroes) {
        std::printf("RUNSCORE %zu %s %s %d\n", k, s.name.c_str(), s.archetype,
                    s.score);
      }
    }
    std::map<std::string, std::pair<double, int>> roleScore;
    for (const RunStats& r : runs) {
      for (const HeroStats& s : r.heroes) {
        roleScore[s.archetype].first += s.score;
        roleScore[s.archetype].second++;
      }
    }
    for (const auto& [role, sum] : roleScore) {
      std::printf("ROLEMEAN %s %.0f %d\n", role.c_str(), sum.first, sum.second);
    }
  }
}

// CPU builds (H3, #123): which end-state build each hero worked toward
// and how far along it was when the match ended (core genus plus each deep
// tier; see CpuBuilds::completion).
void printBuilds(const std::vector<RunStats>& runs) {
  const size_t n = runs.size();
  assert(n > 0);
  std::printf("\nBuilds (H3): chosen per match, and how complete at the end\n");
  for (size_t h = 0; h < runs[0].heroes.size(); h++) {
    std::map<int, std::pair<int, float>> byBuild;
    std::map<int, float> buildScore;  // G5 (#127): which builds carry
    float done = 0.0f;
    int ascended = 0;
    int items = 0;
    for (const RunStats& r : runs) {
      const HeroStats& s = r.heroes[h];
      auto& entry = byBuild[s.build];
      entry.first++;
      entry.second += s.buildDone;
      buildScore[s.build] += static_cast<float>(s.score);
      done += s.buildDone;
      ascended += s.ascended;
      items += s.items;
    }
    std::printf("%-11s %4.1f items, %3.0f%% complete, Exalted %d/%zu:",
                runs[0].heroes[h].name.c_str(), static_cast<float>(items) / n,
                100.0f * done / n, ascended, n);
    for (const auto& [b, entry] : byBuild) {
      std::printf(" %s x%d (%.0f%%, %.0f pts)", CpuBuilds::build(b).name,
                  entry.first, 100.0f * entry.second / entry.first,
                  buildScore[b] / entry.first);
    }
    std::printf("\n");
  }
}

// The batch table: per-hero means over every seed, then the crew.
void printTable(const Options& opts, unsigned firstSeed,
                const std::vector<RunStats>& runs) {
  const size_t n = runs.size();
  assert(n > 0);
  const size_t heroCount = runs[0].heroes.size();
  int wins = 0;
  int completedRounds = 0;
  float seconds = 0.0f, combat = 0.0f, dead = 0.0f;
  for (const RunStats& r : runs) {
    wins += r.result == Arena::MatchPhase::Victory;
    completedRounds += r.result == Arena::MatchPhase::Intermission;
    seconds += r.seconds;
    combat += r.combatSec;
    dead += r.deadSec;
  }
  std::printf("ArenaSim batch: %s, %zu seeds (%u..%u), map %s%s%s\n",
              opts.botList.c_str(), n, firstSeed,
              firstSeed + static_cast<unsigned>(n) - 1, opts.mapPath.c_str(),
              opts.god ? ", god mode" : "", opts.suits ? ", full suits" : "");
  for (const auto& [name, build] : opts.presets) {
    std::printf("Preset: %s has %s from round 1 (no slotting after)\n",
                name.c_str(), CpuBuilds::build(build).name);
  }
  for (const std::string& name : opts.bare) {
    std::printf("Bare: %s keeps an empty suit\n", name.c_str());
  }
  std::printf("Breadth: tier-3 talents per suit %d (0 = no limit)\n",
              Arena::suitTier3Cap());
  std::printf("Per hero, mean per match:\n\n");
  std::printf("%-11s %-9s %10s %6s %9s %9s %8s %9s %9s\n", "hero", "role",
              "<half hp s", "downs", "hp lost", "heal out", "heal %",
              "self heal", "dmg out");
  float crewTaken = 0.0f, crewHealed = 0.0f;
  int crewDowns = 0;
  for (size_t h = 0; h < heroCount; h++) {
    float under = 0, taken = 0, healed = 0, self = 0, dealt = 0;
    int downs = 0;
    for (const RunStats& r : runs) {
      const HeroStats& s = r.heroes[h];
      under += s.underHalfSec;
      downs += s.downs;
      taken += s.hpLost;
      healed += s.healingGiven;
      self += s.selfHealing;
      dealt += s.damageDealt;
    }
    crewDowns += downs;
    crewTaken += taken;
    crewHealed += healed;
    const HeroStats& first = runs[0].heroes[h];
    // Healing given as a share of everyone else's damage taken.
    float othersTaken = 0.0f;
    for (const RunStats& r : runs) {
      for (size_t o = 0; o < heroCount; o++) {
        if (o != h) othersTaken += r.heroes[o].hpLost;
      }
    }
    std::printf("%-11s %-9s %10.1f %6.2f %9.0f %9.0f %7.1f%% %9.0f %9.0f\n",
                first.name.c_str(), first.archetype, under / n,
                static_cast<float>(downs) / n, taken / n, healed / n,
                othersTaken > 0.0f ? 100.0f * healed / othersTaken : 0.0f,
                self / n, dealt / n);
  }
  if (opts.rounds > 0) {
    std::printf("\nCrew: %d/%zu reached the %d-round cutoff", completedRounds,
                n, opts.rounds);
  } else {
    std::printf("\nCrew: %d/%zu victories", wins, n);
  }
  std::printf(
      ", %.0f s per run, %.0f s in fights, "
      "healing covers %.1f%% of health lost\n",
      seconds / n, combat / n,
      crewTaken > 0.0f ? 100.0f * crewHealed / crewTaken : 0.0f);
  std::printf("Crew downs: %.2f per run\n", static_cast<float>(crewDowns) / n);
  // Spread across runs (#158): one build's 20-seed batch means ranged from
  // 34.6% to 39.6% over five seed ranges, wider than the standard error
  // alone suggests, so one batch is not evidence of a regression.
  float deadPctSum = 0.0f, deadPctSq = 0.0f;
  for (const RunStats& r : runs) {
    float pct = r.combatSec > 0.0f ? 100.0f * r.deadSec / r.combatSec : 0.0f;
    deadPctSum += pct;
    deadPctSq += pct * pct;
  }
  const float deadPctMean = deadPctSum / n;
  const float deadPctSd =
      n > 1 ? std::sqrt(
                  std::max(0.0f, (deadPctSq - n * deadPctMean * deadPctMean) /
                                     static_cast<float>(n - 1)))
            : 0.0f;
  std::printf(
      "Dead time: %.1f s per run (%.1f%% of fighting time with no "
      "enemy within %.0f px of any hero)\n",
      dead / n, combat > 0.0f ? 100.0f * dead / combat : 0.0f, DEAD_TIME_RANGE);
  std::printf(
      "  per run: %.1f%% +/- %.1f (sd), mean +/- %.1f (standard "
      "error); batches swing ~5 points, check several --seed "
      "ranges\n",
      deadPctMean, deadPctSd,
      n > 0 ? deadPctSd / std::sqrt(static_cast<float>(n)) : 0.0f);
  int prowlerPacks = 0, prowlerBehemoths = 0;
  float shipDamage = 0.0f, crewQ = 0.0f, crewO = 0.0f;
  for (const RunStats& r : runs) {
    prowlerPacks += r.prowlerPacks;
    prowlerBehemoths += r.prowlerBehemoths;
    shipDamage += r.shipDamage;
    crewQ += r.crewDamageQuestions;
    crewO += r.crewDamageOthers;
  }
  std::printf(
      "Prowler packs (gap fillers): %.1f per run, %.1f with a Behemoth\n",
      static_cast<float>(prowlerPacks) / n,
      static_cast<float>(prowlerBehemoths) / n);
  std::printf("Ship damage: %.0f per run (all enemies)\n", shipDamage / n);
  std::printf(
      "Crew damage taken: %.0f per run from questions, %.0f from "
      "other enemies\n",
      crewQ / n, crewO / n);
  printLossBreakdown(runs);
  std::printf("Pressure: enemy damage x%.2f, questions x%.2f, party healing %s",
              opts.enemyDamage, opts.questionDamageMult,
              opts.partyHealing ? "on" : "off");
  std::printf(", enemy Wound: %s, cap grunt %d behemoth %d other %d, %s",
              opts.wound.refresh ? "refreshes" : "no refresh",
              opts.wound.gruntCap, opts.wound.behemothCap, opts.wound.otherCap,
              opts.wound.scales ? "scales" : "unscaled");
  if (opts.roamingPacks) std::printf(", roaming packs");
  if (!opts.prowlers) std::printf(", no prowlers");
  if (opts.rounds > 0) std::printf(", first %d rounds", opts.rounds);
  std::printf("\n");
  for (const auto& [name, skill] : opts.pilotSkills) {
    std::printf("Pilot skill: %s %d/100\n", name.c_str(), skill);
  }
  if (!opts.idle.empty())
    std::printf("Idle (never attacks): %s\n", opts.idle.c_str());
  if (opts.juggernaut)
    printJuggernauts(runs, opts.trialKind);
  else
    printQuestions(runs);
  float threatSec = 0.0f, onHardest = 0.0f, onDefender = 0.0f;
  for (const RunStats& r : runs) {
    threatSec += r.threatSec;
    onHardest += r.onHardestSec;
    onDefender += r.onDefenderSec;
  }
  if (threatSec > 0.0f) {
    std::printf(
        "Threat: enemies that had been hit fought whoever hit them "
        "hardest %.0f%% of the time; %.0f%% of the rest was on a "
        "Defender\n",
        100.0f * onHardest / threatSec,
        threatSec > onHardest ? 100.0f * onDefender / (threatSec - onHardest)
                              : 0.0f);
  }
  printScoring(runs);
  printBuilds(runs);
}

// Who put Wound or Poison stacks on a hero, as "<bucket>|<enemy kind>".
std::string dotSourceLabel(Simulation& sim, uint32_t playerId,
                           uint32_t sourceId, const char* via, RunStats& out) {
  const auto& players = sim.game().getPlayers();
  const Enemy* enemy =
      sourceId ? sim.game().getEnemySystem()->find(sourceId) : nullptr;
  auto heroName = [&](uint32_t id) -> std::string {
    auto it = players.find(id);
    const Arena::KitInfo* kit =
        it == players.end() ? nullptr : Arena::kitInfo(it->second.characterId);
    return kit ? kit->name : "a crewmate";
  };
  if (std::strcmp(via, "amplified") == 0) return "amplified";
  if (std::strcmp(via, "doubled") == 0) {
    const std::string name = heroName(sourceId);
    return name + (name.back() == 's' ? "' doubling" : "'s doubling");
  }
  if (sourceId == 0) return "the world";
  const bool hero = players.count(sourceId) > 0;
  const bool liveEnemy = enemy && enemy->state != EnemyState::Dead;
  if (hero && liveEnemy) out.ambiguousDotSources++;
  if (liveEnemy || (enemy && !hero)) {
    return std::string("enemies|") + Arena::enemyDef(enemy->type).name;
  }
  if (!hero) return "enemies|(gone)";
  if (sourceId == playerId) return "own kit (" + heroName(sourceId) + ")";
  return "from " + heroName(sourceId);
}

// Sorts each HealthLedger entry into a bucket while the enemy that caused
// it can still be looked up; sampleTick commits it on the next combat tick.
HealthLedger::Sink ledgerSink(Simulation& sim, RunStats& out) {
  return [&sim, &out](const HealthLedger::Entry& e) {
    using HealthLedger::Cause;
    EnemySystem& enemies = *sim.game().getEnemySystem();
    const auto& players = sim.game().getPlayers();
    const Enemy* enemy = e.sourceId ? enemies.find(e.sourceId) : nullptr;
    std::string bucket;
    std::string kind;
    switch (e.cause) {
      case Cause::EnemyHit: {
        assert(enemy);
        kind = Arena::enemyDef(enemy->type).name;
        if (Arena::questionFor(enemy->type)) {
          bucket = "hit: question enemies";
        } else if (enemy->type == Arena::EnemyKind::Boss) {
          bucket = "hit: the boss";
        } else if (enemy->prowler) {
          bucket = "hit: prowlers";
        } else if (enemy->fromRaid) {
          bucket = "hit: raiders";
        } else if (enemy->fromCamp) {
          bucket = "hit: camp guards";
        } else if (sim.game().getMatchDirector()->phase() ==
                   Arena::MatchPhase::BossFight) {
          bucket = "hit: boss-fight adds";
        } else {
          bucket = "hit: other packs";
        }
        break;
      }
      case Cause::EnemyHitOrphan:
        bucket = "hit after its enemy died";
        if (enemy) kind = Arena::enemyDef(enemy->type).name;
        break;
      case Cause::EnemyHazard:
        bucket = "enemy hazard (ground, aura)";
        if (enemy) kind = Arena::enemyDef(enemy->type).name;
        break;
      case Cause::EffectDot: {
        // Split the tick by who put the stacks there (see stacksSink).
        const auto type = static_cast<EffectType>(e.detail);
        const EffectInstance* fx = sim.game()
                                       .getEffectManager()
                                       ->getPlayerEffects(e.playerId)
                                       .findEffect(type);
        const float stacks = fx ? static_cast<float>(fx->stacks) : 0.0f;
        auto& mix = out.dotMix[{e.playerId, e.detail}];
        float sum = 0.0f;
        for (const auto& [label, n] : mix) sum += n;
        if (sum > stacks && sum > 0.0f) {
          for (auto& [label, n] : mix) n *= stacks / sum;  // some left early
          sum = stacks;
        }
        if (sum < stacks || sum <= 0.0f) {
          // Stacks no hook saw: whoever opened the instance.
          mix[dotSourceLabel(sim, e.playerId, e.sourceId, "applied", out)] +=
              std::max(stacks - sum, sum <= 0.0f ? 1.0f : 0.0f);
          sum = 0.0f;
          for (const auto& [label, n] : mix) sum += n;
        }
        const std::string effect = EffectRegistry::getName(type);
        for (const auto& [label, n] : mix) {
          if (n <= 0.0f) continue;
          const size_t bar = label.find('|');
          RunStats::Loss loss{
              e.playerId, effect + ": " + label.substr(0, bar),
              bar == std::string::npos ? "" : label.substr(bar + 1),
              e.amount * n / sum};
          out.pendingLoss.push_back(loss);
        }
        return;
      }
      default:
        bucket = HealthLedger::causeName(e.cause);
        break;
    }
    out.pendingLoss.push_back({e.playerId, bucket, kind, e.amount});
  };
}

// One server, `opts.matches` matches. Fills `out` and returns the exit
// code a single run would have.
int runMatch(const Options& opts, unsigned seed, RunStats& out) {
  const std::string& mapPath = opts.mapPath;
  const std::string& expect = opts.expect;
  const bool quiet = opts.quiet;
  const int matches = opts.matches;
  const float minutes = opts.minutes;

  Simulation sim(mapPath, seed);
  sim.game().getMatchDirector()->setRoamingPacks(opts.roamingPacks);
  sim.game().getMatchDirector()->setProwlers(opts.prowlers);
  sim.game().getEnemySystem()->setDamageMultiplier(opts.enemyDamage);
  sim.game().getEnemySystem()->setQuestionDamageMultiplier(
      opts.questionDamageMult);
  sim.game().getEnemySystem()->setWoundRules(opts.wound);
  sim.game().getAbilitySystem()->setPlayerHealingEnabled(opts.partyHealing);
  sim.game().getAbilitySystem()->setPreventedScoring(
      opts.preventedShare, opts.saveScore, opts.controlShare);
  sim.game().getEffectManager()->setPlayerHealingEnabled(opts.partyHealing);
  if (opts.god) sim.setGodMode();
  if (opts.suits) sim.setFullSuits();
  HealthLedger::sink() = ledgerSink(sim, out);
  HealthLedger::stacksSink() = [&sim, &out](const HealthLedger::Stacks& s) {
    auto& mix = out.dotMix[{s.playerId, s.effect}];
    const EffectInstance* fx =
        sim.game()
            .getEffectManager()
            ->getPlayerEffects(s.playerId)
            .findEffect(static_cast<EffectType>(s.effect));
    if (fx && fx->stacks == s.added) mix.clear();  // a fresh instance
    mix[dotSourceLabel(sim, s.playerId, s.sourceId, s.via, out)] +=
        static_cast<float>(s.added);
  };
  struct ClearSink {
    ~ClearSink() {
      HealthLedger::sink() = nullptr;
      HealthLedger::stacksSink() = nullptr;
    }
  } clearSink;
  std::stringstream names(opts.botList);
  std::string name;
  while (std::getline(names, name, ',')) {
    if (characterIdByName(name) == 0) {
      std::fprintf(stderr, "unknown or unplayable character: %s\n",
                   name.c_str());
      return 2;
    }
    sim.addBot(name);
  }
  if (!opts.idle.empty()) {
    if (opts.botList.find(opts.idle) == std::string::npos) {
      std::fprintf(stderr, "--idle %s is not in --bots\n", opts.idle.c_str());
      return 2;
    }
    sim.setIdle(opts.idle);
  }
  if (!applyCrewOptions(sim, opts)) return 2;

  for (const auto& [name, skill] : opts.pilotSkills) {
    if (!sim.setPilotSkill(name, skill)) {
      std::fprintf(stderr, "--pilot %s is not in --bots\n", name.c_str());
      return 2;
    }
  }
  for (const auto& [name, build] : opts.presets) {
    if (!sim.setPreset(name, build)) {
      std::fprintf(stderr, "--preset %s is not in --bots\n", name.c_str());
      return 2;
    }
  }
  for (const std::string& name : opts.bare) {
    if (!sim.setBare(name)) {
      std::fprintf(stderr, "--bare %s is not in --bots\n", name.c_str());
      return 2;
    }
  }

  MatchDirector& director = *sim.game().getMatchDirector();
  // A single-kind trial measures that kind alone.
  director.setQuestionsEnabled(!opts.juggernaut && !opts.noQuestions);
  Arena::MatchPhase lastPhase = director.phase();
  int lastRound = 0;
  const uint64_t maxTicks = static_cast<uint64_t>(minutes * 60.0f * 60.0f);
  int peakEnemies = 0;

  // Maps with several crash sites: where this match landed, and that only
  // that site's objectives were live (all of them near its ship).
  auto reportLanding = [&](int match) {
    if (sim.game().getLandingSite() < 0) return;
    ObjectiveSystem* objectives = sim.game().getObjectiveSystem();
    float farthest = 0.0f;
    int count = 0;
    int shared = 0;
    for (const Objective& o : objectives->getObjectives()) {
      farthest = std::max(farthest, std::hypot(o.x - sim.game().getShipX(),
                                               o.y - sim.game().getShipY()));
      shared += __builtin_popcount(o.sites) > 1;
      count++;
    }
    std::printf(
        "match %d: landing site %d at (%.0f, %.0f): %d objectives in play "
        "(%d shared with another site), farthest %.0f px from the ship\n",
        match, sim.game().getLandingSite(), sim.game().getShipX(),
        sim.game().getShipY(), count, shared, farthest);
  };
  std::vector<int> landedOn;
  bool countedEnd = false;
  bool repeatedSite = false;
  // Issue #51: the ship never moves within a match, and the finale gathers
  // the crew where it actually landed, and the Matriarch arrives there.
  float matchShipX = 0.0f, matchShipY = 0.0f;
  bool haveMatchShip = false;
  bool checkedBossArrival = false;
  bool finaleMoved = false;

  // Objectives done (crew brain spike): each one that turns Completed, and
  // every one that was in play at some point.
  std::map<uint32_t, ObjectiveState> objectiveWas;
  std::map<std::string, int> objectivesDone, objectivesSeen;
  // Time to kill: from an enemy's first lost health to its death, per kind
  // (playtest 2026-12-06: "packs die before I can cast a single spell").
  std::map<uint32_t, int> hurtSince;
  std::map<std::string, std::vector<float>> ttk;
  // Watchdog: a tick that takes far longer than its 16 ms says where the sim
  // is stuck (planet.tmx once looked hung: every move scanned 5,400 shapes).
  using WallClock = std::chrono::steady_clock;
  int slowTicksReported = 0;
  while (sim.ticks() < maxTicks) {
    const auto tickStart = WallClock::now();
    sim.step();
    for (const auto& [id, e] : sim.game().getEnemySystem()->getEnemies()) {
      if (e.trainingDummy || e.maxHealth <= 0.0f) continue;
      auto h = hurtSince.find(id);
      if (e.state == EnemyState::Dead) {
        if (h != hurtSince.end() && h->second >= 0) {
          std::string label = Arena::enemyDef(e.type).name;
          if (e.packRole == Arena::PackRole::Brute)
            label += " (Brute)";
          else if (e.elite)
            label += " (elite)";
          ttk[label].push_back((sim.ticks() - h->second) / 60.0f);
          h->second = -1;
        }
      } else if (h == hurtSince.end() && e.health < e.maxHealth) {
        hurtSince[id] = static_cast<int>(sim.ticks());
      }
    }
    // GAMBIT_SIM_DEBUG: what the crew brain is on, once a second.
    if (std::getenv("GAMBIT_SIM_DEBUG") && sim.crewBrain() &&
        sim.ticks() % 60 == 0) {
      CrewBrain& b = *sim.crewBrain();
      const Objective* o =
          b.objectiveId() && sim.game().getObjectiveSystem()
              ? sim.game().getObjectiveSystem()->getObjective(b.objectiveId())
              : nullptr;
      std::printf("  [%5.0fs] crew %s, objective %s, worker %u;",
                  sim.ticks() / 60.0f, Crew::modeName(b.mode()),
                  o ? objectiveTypeToString(o->type).c_str() : "-",
                  b.workerId());
      for (auto& [pid, p] : sim.game().getPlayers()) {
        if (p.characterId) std::printf(" p%u scrap %d", pid, p.scrapCarried);
      }
      std::printf("\n");
    }
    if (ObjectiveSystem* objs = sim.game().getObjectiveSystem()) {
      for (const Objective& o : objs->getObjectives()) {
        auto was = objectiveWas.find(o.id);
        if (was == objectiveWas.end()) {
          objectivesSeen[objectiveTypeToString(o.type)]++;
          objectiveWas[o.id] = o.state;
          continue;
        }
        if (o.state == ObjectiveState::Completed &&
            was->second != ObjectiveState::Completed) {
          objectivesDone[objectiveTypeToString(o.type)]++;
        }
        was->second = o.state;
      }
    }
    Arena::MatchPhase phase = director.phase();
    const double tickMs =
        std::chrono::duration<double, std::milli>(WallClock::now() - tickStart)
            .count();
    if (tickMs > opts.slowTickMs && slowTicksReported < 3) {
      slowTicksReported++;
      std::fprintf(stderr,
                   "seed %u: slow tick %llu took %.0f ms (phase %d, %d "
                   "enemies alive, map %s)\n",
                   seed, static_cast<unsigned long long>(sim.ticks()), tickMs,
                   static_cast<int>(phase),
                   static_cast<int>(sim.game().getEnemySystem()->livingCount()),
                   mapPath.c_str());
    }
    peakEnemies =
        std::max(peakEnemies, sim.game().getEnemySystem()->livingCount());
    sampleTick(sim, phase, out);
    if (opts.juggernaut)
      juggernautTick(sim, phase, opts.trialKind, out);
    else
      questionTick(sim, out);

    {
      const MatchStatePacket st = director.buildState();
      if (phase == Arena::MatchPhase::Lobby ||
          phase == Arena::MatchPhase::Victory ||
          phase == Arena::MatchPhase::Defeat) {
        haveMatchShip = false;  // the next match may land somewhere new
        checkedBossArrival = false;
      } else if (!haveMatchShip) {
        matchShipX = st.shipX;
        matchShipY = st.shipY;
        haveMatchShip = true;
      } else if (st.shipX != matchShipX || st.shipY != matchShipY) {
        std::printf(
            "ERROR: the ship moved mid-match (%s): (%.0f, %.0f) -> "
            "(%.0f, %.0f)\n",
            phaseName(phase), matchShipX, matchShipY, st.shipX, st.shipY);
        finaleMoved = true;
        matchShipX = st.shipX;
        matchShipY = st.shipY;
      }
      if (phase == Arena::MatchPhase::BossFight && lastPhase != phase) {
        for (const auto& [id, player] : sim.game().getPlayers()) {
          if (player.characterId == 0) continue;
          if (std::hypot(player.x - st.shipX, player.y - st.shipY) > 400.0f) {
            std::printf("ERROR: p%u starts the finale %.0f px from the ship\n",
                        id,
                        std::hypot(player.x - st.shipX, player.y - st.shipY));
            finaleMoved = true;
          }
        }
      }
      if (phase == Arena::MatchPhase::BossFight && !checkedBossArrival &&
          st.bossId != 0) {
        checkedBossArrival = true;
        Enemy* boss = sim.game().getEnemySystem()->find(st.bossId);
        if (boss && std::hypot(boss->x - st.shipX, boss->y - st.shipY) >
                        Arena::Tuning::BOSS_ZONE_RADIUS) {
          std::printf(
              "ERROR: the Matriarch arrives outside the ship's shield\n");
          finaleMoved = true;
        }
      }
    }

    if (opts.rounds > 0 && director.round() >= opts.rounds &&
        phase == Arena::MatchPhase::Intermission)
      break;

    if (phase != lastPhase || director.round() != lastRound) {
      if (!quiet) {
        std::printf("[%6.1fs] %-12s round %d  ship %.0f  enemies %d\n",
                    sim.ticks() / 60.0f, phaseName(phase), director.round(),
                    director.shipHealth(),
                    sim.game().getEnemySystem()->livingCount());
        for (const auto& [id, player] : sim.game().getPlayers()) {
          int nodes = 0, deepest = 0, unslotted = 0;
          for (int n = 0; n < Arena::suitNodeCount(); n++) {
            if (player.nodeGenus[n] == Arena::Genus::None) continue;
            nodes++;
            deepest = std::max<int>(deepest, Arena::suitNode(n).tier);
          }
          for (const auto& genusRow : player.infusionInventory) {
            for (const auto& partRow : genusRow) {
              for (uint8_t count : partRow) unslotted += count;
            }
          }
          std::printf(
              "           p%u %-8s hp %3.0f/%3.0f score %5d kills %3d deaths "
              "%d core %s +%d nodes (deepest tier %d, %d in pack)%s%s\n",
              id, sim.allBots()[id - 1].name.c_str(), player.health,
              player.maxHealth, player.score, player.kills, player.deaths,
              Arena::genusName(player.coreGenus), nodes, deepest, unslotted,
              player.ascendedGenus != Arena::Genus::None ? " ascended " : "",
              player.ascendedGenus != Arena::Genus::None
                  ? Arena::genusName(player.ascendedGenus)
                  : "");
        }
      }
      lastPhase = phase;
      lastRound = director.round();
    }
    if (phase == Arena::MatchPhase::Victory ||
        phase == Arena::MatchPhase::Defeat) {
      if (!countedEnd) {
        countedEnd = true;
        int site = sim.game().getLandingSite();
        if (!landedOn.empty() && site >= 0 && site == landedOn.back()) {
          repeatedSite = true;
        }
        landedOn.push_back(site);
        reportLanding(static_cast<int>(landedOn.size()));
        if (static_cast<int>(landedOn.size()) >= matches) break;
      }
    } else {
      countedEnd = false;
    }
  }

  Arena::MatchPhase result = director.phase();
  float seconds = sim.ticks() / 60.0f;
  out.result = result;
  out.seconds = seconds;
  out.prowlerPacks = director.prowlerPacksThisMatch();
  out.prowlerBehemoths = director.prowlerBehemothsThisMatch();
  for (const Bot& bot : sim.allBots()) {
    const Player& player = sim.game().getPlayers().at(bot.id);
    if (out.heroes.size() < bot.id) out.heroes.resize(bot.id);
    HeroStats& hero = out.heroes[bot.id - 1];
    hero.name = bot.name;
    const Arena::KitInfo* kit = Arena::kitInfo(bot.characterId);
    hero.archetype = kit ? Arena::archetypeName(kit->archetype) : "?";
    if (kit) hero.role = kit->archetype;
    hero.downs = player.deaths;
    hero.score = player.score;
    hero.setupPoints = player.setupPoints;
    hero.build = bot.build;
    hero.buildDone = CpuBuilds::completion(player, CpuBuilds::build(bot.build));
    hero.ascended = player.ascendedGenus != Arena::Genus::None;
    hero.items = player.coreGenus != Arena::Genus::None
                     ? Arena::gradeRawCount(player.coreGrade)
                     : 0;
    for (int n = 0; n < Arena::suitNodeCount(); n++) {
      if (player.nodeGenus[n] != Arena::Genus::None) {
        hero.items += Arena::gradeRawCount(player.nodeGrade[n]);
      }
    }
    for (const auto& genusRow : player.infusionInventory)
      for (const auto& partRow : genusRow)
        for (int grade = 0; grade < Arena::GRADE_COUNT; grade++)
          hero.items += partRow[grade] * Arena::gradeRawCount(grade + 1);
    const auto& tallies = sim.game().getAbilitySystem()->tallies();
    auto t = tallies.find(bot.id);
    if (t != tallies.end()) {
      hero.healingGiven = t->second.healingGiven;
      hero.selfHealing = t->second.selfHealing;
      hero.damageDealt = 0.0f;
      for (float d : t->second.damageDealt) hero.damageDealt += d;
      hero.setupDamage = t->second.setupDamage;
      hero.preventedPoints = t->second.preventedPoints;
      for (int k = 0; k < static_cast<int>(AbilitySystem::Prevent::Count); k++)
        hero.prevented[k] = t->second.prevented[k];
      hero.preventedSelf = t->second.preventedSelf;
      hero.preventedCapped = t->second.preventedCapped;
      hero.saves = t->second.saves;
      hero.plays = t->second.plays;
      hero.playCaught = t->second.playCaught;
      hero.questionDamage =
          t->second.damageDealt[static_cast<int>(opts.trialKind)];
      for (int qi = 0; qi < Arena::QUESTION_COUNT; qi++) {
        hero.questionKindDamage[qi] =
            t->second.damageDealt[static_cast<int>(Arena::QUESTIONS[qi].kind)];
      }
    }
  }
  if (opts.batch) {
    bool done = result == Arena::MatchPhase::Victory ||
                result == Arena::MatchPhase::Defeat ||
                (opts.rounds > 0 && result == Arena::MatchPhase::Intermission);
    return done ? 0 : 1;
  }
  std::printf("\nresult: %s after %.0fs of game time (round %d)\n",
              phaseName(result), seconds, director.round());
  std::printf("peak enemies alive: %d\n", peakEnemies);
  {
    int done = 0, seen = 0;
    for (auto& [t, n] : objectivesDone) done += n;
    for (auto& [t, n] : objectivesSeen) seen += n;
    std::printf("objectives completed: %d of %d in play:", done, seen);
    for (auto& [t, n] : objectivesSeen) {
      std::printf(" %s %d/%d", t.c_str(),
                  objectivesDone.count(t) ? objectivesDone[t] : 0, n);
    }
    std::printf("\n");
  }
  std::printf("time to kill (first hit to death), median / p90 seconds:\n");
  for (auto& [label, v] : ttk) {
    std::sort(v.begin(), v.end());
    std::printf("  %-32s %4zu killed  %5.1f / %5.1f\n", label.c_str(), v.size(),
                v[v.size() / 2], v[std::min(v.size() - 1, v.size() * 9 / 10)]);
  }
  if (opts.juggernaut)
    printJuggernauts({out}, opts.trialKind);
  else
    printQuestions({out});
  if (repeatedSite) {
    std::printf("ERROR: two matches in a row landed on the same site\n");
    return 1;
  }
  if (finaleMoved) return 1;
  if (static_cast<int>(landedOn.size()) < matches) {
    std::printf("ERROR: only %zu of %d matches finished\n", landedOn.size(),
                matches);
    return 1;
  }
  std::printf("server -> all clients: %.1f KB/s, %.0f packets/s\n",
              sim.bytesSent() / 1024.0 / seconds, sim.packetsSent() / seconds);
  for (const Bot& bot : sim.allBots()) {
    const Player& player = sim.game().getPlayers().at(bot.id);
    std::printf(
        "  %-8s score %5d  kills %3d  deaths %d  casts LMB %d RMB %d Q %d "
        "SHIFT %d E %d\n",
        bot.name.c_str(), player.score, player.kills, player.deaths,
        bot.abilityCasts[0], bot.abilityCasts[1], bot.abilityCasts[2],
        bot.abilityCasts[3], bot.abilityCasts[4]);
  }

  bool finished = result == Arena::MatchPhase::Victory ||
                  result == Arena::MatchPhase::Defeat;
  if (!finished) {
    std::fprintf(stderr, "match did not finish within %.0f minutes\n", minutes);
    return 1;
  }
  if (expect == "victory" && result != Arena::MatchPhase::Victory) return 1;
  if (expect == "defeat" && result != Arena::MatchPhase::Defeat) return 1;
  return 0;
}

bool checkRolePilots() {
  using namespace Arena;
  MatchStatePacket match;
  match.phase = static_cast<uint8_t>(MatchPhase::Round);
  match.timeRemaining = 100.0f;
  match.zoneRadius = 1600.0f;
  std::unordered_map<uint32_t, Player> players;
  std::unordered_map<uint32_t, Enemy> enemies;
  const auto hero = [&](uint32_t id, uint32_t character, float x,
                        float health) {
    auto& p = players[id];
    p.id = id;
    p.characterId = character;
    p.x = x;
    p.maxHealth = 300.0f;
    p.health = health;
  };
  const auto foe = [&](uint32_t id, EnemyKind kind, float x, float y = 0.0f) {
    auto& e = enemies[id];
    e.id = id;
    e.type = kind;
    e.x = x;
    e.y = y;
  };
  std::mt19937 rng(7);
  const auto drive = [&](uint32_t id) {
    CrewPilot pilot;
    return pilot.drive(players.at(id), players, enemies, match, nullptr, rng,
                       Config::Timing::TARGET_DELTA_MS, 1);
  };
  const auto require = [](bool condition, const char* message) {
    if (!condition) std::fprintf(stderr, "Role pilot: %s\n", message);
    return condition;
  };

  // Isaac (ISAAC_KIT.md): the big heal on whoever is going down, the cheap
  // one when mana is short, a save for a life in danger, and Ray (then his
  // auto-attack) when nobody needs him.
  hero(1, CharacterId::Isaac, 0.0f, 300.0f);
  hero(2, CharacterId::Suds, 150.0f, 290.0f);
  hero(3, CharacterId::Gravon, 350.0f, 130.0f);
  players.at(1).resource = 100;
  foe(11, EnemyKind::VenoxaridGrunt, 90.0f);
  auto input = drive(1);
  if (!require(input.buttons == InputButtons::Special && input.aimX == 350.0f,
               "Benediction goes to the ally with greatest need"))
    return false;
  players.at(1).resource = 10;
  input = drive(1);
  if (!require(input.buttons == InputButtons::Secondary && input.aimX == 350.0f,
               "Mending patches them when mana is short"))
    return false;
  players.at(1).resource = 100;
  players.at(3).health = 90.0f;
  input = drive(1);
  if (!require(
          input.buttons == (InputButtons::Mobility | InputButtons::Secondary) &&
              input.aimX == 350.0f,
          "Sanctuary covers a life in danger"))
    return false;

  players.at(3).health = 300.0f;
  input = drive(1);
  // Slot 5 is Rekindle (a battle rez; it was Ray of Benevolence before
  // permadeath): he does not spend it when nobody is down.
  if (!require(input.buttons == 0 && input.attackTargetId != 0,
               "Palm of Light, and no Rekindle, when nobody needs him"))
    return false;
  // A body in reach: Rekindle on it, aimed at the ally.
  players.at(3).health = 0.0f;
  input = drive(1);
  if (!require(
          input.buttons == (InputButtons::Mobility | InputButtons::Special) &&
              input.hoverAllyId == 3 && input.aimX == players.at(3).x,
          "Rekindle on a fallen crewmate in reach"))
    return false;
  players.at(3).soulSpent = true;
  input = drive(1);
  if (!require(input.buttons == 0, "No Rekindle on a Soul Spent body"))
    return false;
  players.at(3).soulSpent = false;
  players.at(3).health = 300.0f;

  enemies.clear();
  players.at(3).x = 0.0f;
  players.at(3).health = 300.0f;
  foe(21, EnemyKind::VenoxaridGrunt, -75.0f);
  foe(22, EnemyKind::VenoxaridGrunt, 80.0f);
  foe(23, EnemyKind::VenoxaridGrunt, 120.0f, 25.0f);
  foe(24, EnemyKind::VenoxaridGrunt, 145.0f, -30.0f);
  input = drive(3);
  if (!require(input.attackTargetId == 22,
               "Striker attacks a cluster over an isolated nearer enemy"))
    return false;
  enemies.at(22).type = EnemyKind::VenoxaridJuggernaut;
  enemies.at(22).x = -105.0f;
  input = drive(3);
  if (!require(input.attackTargetId == 22,
               "Striker prioritizes the Juggernaut")) {
    return false;
  }

  hero(4, CharacterId::Zephyr, 0.0f, 300.0f);
  foe(25, EnemyKind::VenoxaridChanneler, 260.0f, 160.0f);
  enemies.at(25).channeling = true;
  input = drive(4);
  if (!require(input.attackTargetId == 25 && input.aimX == 260.0f,
               "Playmaker interrupts a Channeler before attacking the pack")) {
    return false;
  }

  enemies.clear();
  players.at(2).x = 150.0f;
  players.at(2).health = 300.0f;
  foe(26, EnemyKind::VenoxaridBehemoth, 280.0f);
  input = drive(2);
  if (!require(input.moveX > 0 && input.attackTargetId == 0,
               "Defender steps into the Behemoth's path"))
    return false;

  enemies.clear();
  players.at(2).x = 1350.0f;
  foe(27, EnemyKind::VenoxaridGrunt, 200.0f);
  enemies.at(27).targetShip = true;
  foe(28, EnemyKind::VenoxaridGrunt, 1450.0f);
  input = drive(2);
  return require(input.moveX < 0,
                 "Defender breaks off a nearby fight to intercept a raid");
}

// Exercise the live lobby and server-owned pilots through the same packet
// entry points as a connected human.
bool checkManagedCrew() {
  Simulation sim("assets/maps/arena.tmx", 7, true);
  auto& game = sim.game();
  auto& players = game.getPlayers();
  auto& director = *game.getMatchDirector();
  const auto fail = [](const char* stage) {
    std::fprintf(stderr, "Managed crew failed during %s\n", stage);
    return false;
  };
  const auto select = [](uint32_t playerId, uint32_t characterId) {
    CharacterSelectedPacket pick;
    pick.characterId = characterId;
    sendPacket(playerId, serialize(pick));
  };
  const auto hasCrew = [&](size_t cpuCount) {
    std::set<Arena::Archetype> roles;
    size_t cpus = 0;
    size_t participants = 0;
    for (const auto& [id, player] : players) {
      if (!player.characterId) continue;
      const auto* kit = Arena::kitInfo(player.characterId);
      if (!kit) return false;
      roles.insert(Arena::crewRole(*kit));
      ++participants;
      if (isCpuPlayer(id)) ++cpus;
    }
    return participants == std::size(Arena::CREW_ROLES) &&
           roles.size() == participants && cpus == cpuCount;
  };

  size_t kits = 0;
  for (auto role : Arena::CREW_ROLES) {
    for (auto character : Arena::charactersForRole(role)) {
      EventBus::instance().publish(ClientConnectedEvent{1});
      select(1, character);
      sim.step();
      if (director.phase() != Arena::MatchPhase::Intro ||
          players.at(1).characterId != character || !hasCrew(3)) {
        std::fprintf(stderr, "Solo crew failed for character %u\n", character);
        return false;
      }
      EventBus::instance().publish(ClientDisconnectedEvent{1});
      if (!players.empty() || director.phase() != Arena::MatchPhase::Lobby) {
        return fail("disconnect cleanup");
      }
      ++kits;
    }
  }
  if (kits != 21) return fail("playable roster count");

  EventBus::instance().publish(ClientConnectedEvent{1});
  EventBus::instance().publish(ClientConnectedEvent{2});
  select(1, Arena::CharacterId::Wade);
  select(2, Arena::CharacterId::Mina);  // two Strikers
  sim.step();
  if (director.phase() != Arena::MatchPhase::Lobby ||
      players.at(2).characterId != 0)
    return fail("duplicate role rejection");
  select(2, Arena::CharacterId::Isaac);
  sim.step();
  // Co-op: everyone picked, but the run waits for the host's Start.
  if (director.phase() != Arena::MatchPhase::Lobby)
    return fail("co-op lobby waits");
  {
    PlayerReadyPacket start;
    start.ready = 1;
    sendPacket(2, serialize(start));  // not the host
    sim.step();
    if (director.phase() != Arena::MatchPhase::Lobby)
      return fail("only the host starts");
    sendPacket(1, serialize(start));
    sim.step();
  }
  if (director.phase() != Arena::MatchPhase::Intro || !hasCrew(2))
    return fail("two-player lobby start");

  // Leave and rejoin through the menu. A player takes over the role slot
  // even when a CPU is already playing it.
  select(2, 0);
  if (!hasCrew(3)) return fail("CPU replacement");
  select(2, Arena::CharacterId::Isaac);
  if (!hasCrew(2)) return fail("human rejoin");
  EventBus::instance().publish(ClientDisconnectedEvent{2});
  if (!hasCrew(3)) return fail("CPU replacement");

  // Rejoin mid-run: a dropped player's hero is held (the CPU flies it),
  // a stranger's token does not claim it, and the right token does.
  {
    const auto hello = [](uint32_t conn, uint64_t token) {
      HelloPacket h;
      h.token = token;
      sendPacket(conn, serialize(h));
    };
    const uint64_t token = 0x5eed1234abcdULL;
    EventBus::instance().publish(ClientConnectedEvent{3});
    hello(3, token);
    select(3, Arena::CharacterId::Isaac);
    if (!hasCrew(2)) return fail("rejoin: takes the slot");
    players.at(3).health = 123.0f;
    EventBus::instance().publish(ClientDisconnectedEvent{3});
    if (players.count(3) == 0 || !game.isHeldForRejoin(3))
      return fail("rejoin: hero held on drop");
    EventBus::instance().publish(ClientConnectedEvent{4});
    hello(4, token ^ 1);
    if (players.count(4) == 0 || !game.isHeldForRejoin(3))
      return fail("rejoin: a wrong token claims nothing");
    select(4, 0);
    EventBus::instance().publish(ClientDisconnectedEvent{4});
    EventBus::instance().publish(ClientConnectedEvent{5});
    hello(5, token);
    if (players.count(5) != 0 || game.isHeldForRejoin(3) ||
        players.at(3).health != 123.0f)
      return fail("rejoin: the token takes the hero back");
    // Back on the hero, packets from the new connection steer it: leaving
    // to the menu frees the slot for the CPU again.
    select(5, 0);
    if (!hasCrew(3)) return fail("rejoin: the new connection drives the hero");
    EventBus::instance().publish(ClientDisconnectedEvent{5});
    if (players.count(3) != 0) return fail("rejoin: a menu leaver is not held");
    if (!hasCrew(3)) return fail("CPU replacement after rejoin");
  }

  PlayerReadyPacket ready;
  ready.ready = 1;
  sendPacket(1, serialize(ready));
  for (int i = 0; i < 1200 && !director.inCombat(); ++i) sim.step();
  if (!director.inCombat()) return fail("intro completion");

  auto cpu =
      std::find_if(players.begin(), players.end(),
                   [](const auto& entry) { return isCpuPlayer(entry.first); });
  auto& hero = players.at(1);
  hero.x = cpu->second.x;
  hero.y = cpu->second.y;
  hero.health = 0.0f;
  const float startX = cpu->second.x;
  const float startY = cpu->second.y;
  for (int i = 0; i < 360 && hero.isDead(); ++i) sim.step();
  if (hero.isDead()) return fail("revival");

  // H3 (#123): server CPUs work their suits toward a build, through the
  // same director calls a player's packets reach.
  for (auto& [id, player] : players) {
    if (!isCpuPlayer(id)) continue;
    for (int g = 1; g <= Arena::GENUS_COUNT; g++) {
      for (int k = 0; k < 3; k++) {
        Infusions::addToInventory(player, static_cast<Arena::Genus>(g),
                                  Arena::InfusionPart::Talon);
      }
    }
  }

  bool moved = false;
  bool fought = false;
  CrewPilot humanPilot;
  std::mt19937 rng(7);
  for (int i = 0; i < 20 * 60 * 60; ++i) {
    const auto phase = director.phase();
    if (phase == Arena::MatchPhase::Victory ||
        phase == Arena::MatchPhase::Defeat) {
      if (!moved || !fought || !hasCrew(3)) return fail("combat participation");
      for (const auto& [id, player] : players) {
        if (isCpuPlayer(id) && player.coreGenus == Arena::Genus::None) {
          return fail("CPU suit work");
        }
      }
      return true;
    }
    if (phase == Arena::MatchPhase::Intermission)
      sendPacket(1, serialize(ready));
    const auto input = humanPilot.drive(
        hero, players, game.getEnemySystem()->getEnemies(),
        director.buildState(), game.getAbilitySystem()->collisionSystem(), rng,
        Config::Timing::TARGET_DELTA_MS, sim.ticks());
    sendPacket(1, serialize(input));
    sim.step();
    moved |=
        Orders::distance(startX, startY, cpu->second.x, cpu->second.y) > 60.0f;
    for (const auto& [id, player] : players) {
      if (isCpuPlayer(id) &&
          (player.cooldownMs[0] > 0.0f || player.kills > 0)) {
        fought = true;
      }
    }
  }
  std::fprintf(stderr, "Final phase: %s\n", phaseName(director.phase()));
  return fail("match completion");
}

// "Rejoin mid-run keeps your place": client 2 drops in the middle of a pull
// and comes back, twice. The hero it plays stays where it stands (position,
// health, cooldowns) when the CPU takes it over and when the player returns,
// and no second hero appears. A stranger's token claims nothing.
bool checkRejoinMidPull() {
  MatchDirector::instanceMode = true;
  Simulation sim(INSTANCE_MAP, 11, true);
  auto& game = sim.game();
  auto& players = game.getPlayers();
  auto& enemies = game.getEnemySystem()->getEnemies();
  auto& director = *game.getMatchDirector();
  const auto fail = [](const char* stage) {
    std::fprintf(stderr, "Rejoin mid-pull failed during %s\n", stage);
    return false;
  };
  const auto hello = [](uint32_t conn, uint64_t token) {
    HelloPacket h;
    h.token = token;
    sendPacket(conn, serialize(h));
  };
  const auto select = [](uint32_t conn, uint32_t characterId) {
    CharacterSelectedPacket pick;
    pick.characterId = characterId;
    sendPacket(conn, serialize(pick));
  };
  const auto heroes = [&] {
    size_t n = 0;
    for (const auto& [id, p] : players) n += p.characterId != 0;
    return n;
  };
  const auto engaged = [&] {
    for (const auto& [id, e] : enemies) {
      if (e.state != EnemyState::Dead && e.targetPlayerId != 0 &&
          (e.state == EnemyState::Chase || e.state == EnemyState::Attack)) {
        return true;
      }
    }
    return false;
  };

  const uint64_t tokenOne = 0xa11ce0001ULL, tokenTwo = 0xb0b0002ULL;
  EventBus::instance().publish(ClientConnectedEvent{1});
  hello(1, tokenOne);
  select(1, Arena::CharacterId::Wade);
  EventBus::instance().publish(ClientConnectedEvent{2});
  hello(2, tokenTwo);
  select(2, Arena::CharacterId::Isaac);
  sim.step();
  PlayerReadyPacket start;
  start.ready = 1;
  sendPacket(1, serialize(start));
  for (int i = 0; i < 2400 && !director.inCombat(); ++i) {
    sim.step();
    if (director.phase() == Arena::MatchPhase::Intro)
      sendPacket(1, serialize(start));
  }
  if (!director.inCombat()) return fail("start of the run");
  const size_t crew = heroes();
  if (crew != std::size(Arena::CREW_ROLES)) return fail("crew size");

  // Put the two heroes at the first pull and wait for the pack to engage.
  const Enemy* first = nullptr;
  for (const auto& [id, e] : enemies) {
    if (e.state != EnemyState::Dead && e.pull == 1 &&
        (!first || id < first->id)) {
      first = &e;
    }
  }
  if (!first) return fail("finding the first pull");
  for (uint32_t id : {1u, 2u}) {
    players.at(id).x = first->x - 120.0f;
    players.at(id).y = first->y;
  }
  bool pulling = false;
  for (int i = 0; i < 1200 && !pulling; ++i) {
    sim.step();
    pulling = engaged();
  }
  if (!pulling) return fail("the pull engaging");

  struct Held {
    float x, y, health, cooldown;
  };
  const auto snap = [&] {
    const Player& p = players.at(2);
    return Held{p.x, p.y, p.health, p.cooldownMs[3]};
  };
  const float dt = Config::Timing::TARGET_DELTA_MS;
  // Something running down on the hero, so cooldowns are checked too.
  players.at(2).cooldownMs[3] = 45000.0f;
  players.at(2).health = std::min(players.at(2).health, 317.0f);

  uint32_t conn = 2;
  uint64_t token = tokenTwo;
  for (int round = 1; round <= 2; ++round) {
    const Held before = snap();
    EventBus::instance().publish(ClientDisconnectedEvent{conn});
    // The hero is held where it stands, and nothing was reset.
    if (!game.isHeldForRejoin(2) || players.count(2) == 0)
      return fail("hold on drop");
    const Held held = snap();
    if (held.x != before.x || held.y != before.y ||
        held.health != before.health || held.cooldown != before.cooldown) {
      return fail("the hero changing the instant its player drops");
    }
    if (heroes() != crew) return fail("hero count after the drop");

    // The CPU flies it mid-pull: one tick later it is still right there,
    // its cooldown ran down rather than reset, and nobody else took its id.
    sim.step();
    const Held cpu = snap();
    if (std::hypot(cpu.x - held.x, cpu.y - held.y) > 40.0f)
      return fail("the CPU jumping the hero on takeover");
    if (cpu.cooldown > held.cooldown ||
        cpu.cooldown < held.cooldown - 2.0f * dt)
      return fail("the cooldown continuing under the CPU");
    for (int i = 0; i < 120; ++i) sim.step();
    if (!game.isHeldForRejoin(2) || heroes() != crew)
      return fail("CPU flying the hero");
    if (players.at(2).cooldownMs[3] >= held.cooldown)
      return fail("the cooldown running down under the CPU");

    // A stranger's token claims nothing.
    const uint32_t stranger = 10 + round;
    EventBus::instance().publish(ClientConnectedEvent{stranger});
    hello(stranger, token ^ 0xff);
    if (!game.isHeldForRejoin(2))
      return fail("a wrong token claiming the hero");
    EventBus::instance().publish(ClientDisconnectedEvent{stranger});
    if (heroes() != crew) return fail("hero count after a stranger");

    // Two clients on one machine can share a token file: a client showing
    // the token of a hero whose player is still connected takes nothing.
    const uint32_t twin = 30 + round;
    EventBus::instance().publish(ClientConnectedEvent{twin});
    hello(twin, tokenOne);
    if (players.count(1) == 0 || players.at(1).characterId == 0 ||
        players.count(twin) == 0 || players.at(twin).characterId != 0)
      return fail("a live hero's token taking it over");
    EventBus::instance().publish(ClientDisconnectedEvent{twin});
    if (heroes() != crew) return fail("hero count after a twin");

    // The player returns: same hero, where the CPU left it.
    const Held away = snap();
    const uint32_t back = 20 + round;
    EventBus::instance().publish(ClientConnectedEvent{back});
    hello(back, token);
    if (game.isHeldForRejoin(2)) return fail("the token taking the hero back");
    if (players.count(back) != 0) return fail("a second hero appearing");
    if (heroes() != crew) return fail("hero count after the return");
    const Held home = snap();
    if (home.x != away.x || home.y != away.y || home.health != away.health ||
        home.cooldown != away.cooldown) {
      return fail("the hero changing the instant its player returns");
    }
    sim.step();
    const Held next = snap();
    if (std::hypot(next.x - away.x, next.y - away.y) > 40.0f)
      return fail("the hero jumping after the return");
    if (next.cooldown > away.cooldown ||
        next.cooldown < away.cooldown - 2.0f * dt)
      return fail("the cooldown continuing after the return");
    for (int i = 0; i < 30; ++i) sim.step();
    if (heroes() != crew || players.count(2) == 0)
      return fail("play after the return");
    conn = back;  // the next drop is this connection's
  }
  return true;
}

// ---------------------------------------------------------------------------
// Mythic+ pack trials (docs/design/MPLUS_SPIKE.md)
// ---------------------------------------------------------------------------
struct PullResult {
  bool cleared = false, wiped = false;
  float seconds = 0.0f;
  int deaths[Arena::SLOT_COUNT] = {};
  std::map<std::string, float> lost;  // health lost, by hero
  std::map<std::string, int> died;
  std::map<std::string, int> interrupts;
  std::map<std::string, float> bruteOn;  // brute-ticks on each hero
  float bruteOnDefender = 0.0f, bruteTicks = 0.0f;
  int volleysStarted = 0, volleysInterrupted = 0, volleysLanded = 0;
  int heavyStarted = 0, heavyBlows = 0;
  float heavyOnDefender = 0.0f, heavyOnOthers = 0.0f;
  float opening = 0.0f;
  uint32_t openedBy = 0;  // who the pack went for first
  int openTick = -1;
};

// Ranged heroes and healers should stand off the pack (CrewBrain posts).
bool standsOff(const Player& p) {
  const Arena::KitInfo* kit = Arena::kitInfo(p.characterId);
  if (!kit) return false;
  const auto role = Arena::combatArchetype(*kit, p.resource);
  if (role == Arena::Archetype::Defender) return false;
  if (role == Arena::Archetype::Winger) return true;
  return !Arena::hasAutoAttack(p.characterId) ||
         Arena::attackRange(p.characterId, p.resource) >= 150.0f;
}

// In the front of an enemy that is hitting someone else (its cleaves and
// frontal attacks go where it faces).
bool inFrontArc(const Player& p, const Enemy& e,
                const std::unordered_map<uint32_t, Player>& players) {
  auto victim = players.find(e.targetPlayerId);
  if (victim == players.end() || victim->first == p.id) return false;
  const float d = std::hypot(p.x - e.x, p.y - e.y);
  if (d < 1.0f || d > e.attackRange + e.radius + 70.0f) return false;
  const float fx = victim->second.x - e.x, fy = victim->second.y - e.y;
  const float fl = std::hypot(fx, fy);
  if (fl < 1.0f) return false;
  return ((p.x - e.x) * fx + (p.y - e.y) * fy) / (d * fl) > 0.5f;
}

// --snapshot: a top-down SVG of the crew and the pack. Heroes are circles
// in their role colour (the stand-in human ringed white), enemies red with
// a tick toward their target, CPU spots from the crew brain as crosses.
void writeSnapshot(Simulation& sim, const std::string& path,
                   const std::string& title) {
  auto& players = sim.game().getPlayers();
  auto& enemies = sim.game().getEnemySystem()->getEnemies();
  float cx = 0.0f, cy = 0.0f;
  int n = 0;
  for (auto& [id, p] : players) {
    if (p.characterId == 0) continue;
    cx += p.x;
    cy += p.y;
    n++;
  }
  if (n == 0) return;
  cx /= n;
  cy /= n;
  const float viewW = 1400.0f, viewH = 900.0f, scale = 0.7f;
  const float x0 = cx - viewW / 2, y0 = cy - viewH / 2;
  auto sx = [&](float x) { return (x - x0) * scale; };
  auto sy = [&](float y) { return (y - y0) * scale; };
  std::ofstream f(path);
  f << "<svg xmlns='http://www.w3.org/2000/svg' width='" << viewW * scale
    << "' height='" << viewH * scale + 30 << "' font-family='sans-serif'>\n";
  f << "<rect width='100%' height='100%' fill='#15171c'/>\n";
  // Ground that blocks: terrain sampled on a grid, then solid shapes.
  const CollisionSystem* collision = sim.collisionSystem();
  const TerrainGrid* terrain = collision ? collision->getTerrain() : nullptr;
  for (float y = y0; y < y0 + viewH; y += 16.0f) {
    for (float x = x0; x < x0 + viewW; x += 16.0f) {
      if (terrain && terrain->blockedAt(x + 8, y + 8)) {
        f << "<rect x='" << sx(x) << "' y='" << sy(y) << "' width='"
          << 16 * scale << "' height='" << 16 * scale << "' fill='#3a3f4a'/>\n";
      }
    }
  }
  if (collision) {
    for (const CollisionShape& shape : collision->getShapes()) {
      if (!collision->isSolid(shape)) continue;
      const AABB& b = shape.aabb;
      if (b.x > x0 + viewW || b.x + b.width < x0 || b.y > y0 + viewH ||
          b.y + b.height < y0) {
        continue;
      }
      f << "<rect x='" << sx(b.x) << "' y='" << sy(b.y) << "' width='"
        << b.width * scale << "' height='" << b.height * scale
        << "' fill='#4a505c'/>\n";
    }
  }
  if (sim.crewBrain()) {
    // The navmesh the crew walks on, faint.
    for (const auto& poly : sim.crewBrain()->navigation().polygons()) {
      f << "<polygon points='";
      for (auto [px, py] : poly) f << sx(px) << "," << sy(py) << " ";
      f << "' fill='#2b6f8f' fill-opacity='0.12' stroke='#2b6f8f' "
        << "stroke-opacity='0.35' stroke-width='0.6'/>\n";
    }
  }
  for (auto& [id, e] : enemies) {
    if (e.state == EnemyState::Dead || Arena::isCivilian(e.type)) continue;
    f << "<circle cx='" << sx(e.x) << "' cy='" << sy(e.y) << "' r='"
      << e.radius * scale << "' fill='#c0392b' fill-opacity='0.8'/>\n";
    auto victim = players.find(e.targetPlayerId);
    if (victim != players.end()) {
      const float dx = victim->second.x - e.x, dy = victim->second.y - e.y;
      const float l = std::max(1.0f, std::hypot(dx, dy));
      const float r = e.radius + 22.0f;
      f << "<line x1='" << sx(e.x) << "' y1='" << sy(e.y) << "' x2='"
        << sx(e.x + dx / l * r) << "' y2='" << sy(e.y + dy / l * r)
        << "' stroke='#ff8a7a' stroke-width='2'/>\n";
    }
  }
  CrewBrain* brain = sim.crewBrain();
  for (auto& [id, p] : players) {
    if (p.characterId == 0) continue;
    const Arena::KitInfo* kit = Arena::kitInfo(p.characterId);
    const char* colour = "#e0e0e0";
    switch (Arena::combatArchetype(*kit, p.resource)) {
      case Arena::Archetype::Defender:
        colour = "#4aa3ff";
        break;
      case Arena::Archetype::Striker:
        colour = "#ffb02e";
        break;
      case Arena::Archetype::Winger:
        colour = "#5ee07a";
        break;
      case Arena::Archetype::Playmaker:
        colour = "#c87dff";
        break;
    }
    if (brain) {
      auto t = brain->traces().find(id);
      if (t != brain->traces().end() && t->second.hasSpot) {
        const float tx = sx(t->second.spotX), ty = sy(t->second.spotY);
        f << "<line x1='" << sx(p.x) << "' y1='" << sy(p.y) << "' x2='" << tx
          << "' y2='" << ty << "' stroke='" << colour
          << "' stroke-dasharray='4 3' stroke-opacity='0.6'/>\n";
        f << "<path d='M" << tx - 5 << "," << ty - 5
          << " l10,10 m0,-10 l-10,10'"
          << " stroke='" << colour << "' stroke-width='2'/>\n";
      }
    }
    const bool human = id == sim.human();
    f << "<circle cx='" << sx(p.x) << "' cy='" << sy(p.y) << "' r='"
      << Arena::Tuning::PLAYER_RADIUS * scale + 2 << "' fill='" << colour << "'"
      << (p.isDead() ? " fill-opacity='0.3'" : "")
      << (human ? " stroke='white' stroke-width='3'" : "") << "/>\n";
    f << "<text x='" << sx(p.x) + 14 << "' y='" << sy(p.y) - 10 << "' fill='"
      << colour << "' font-size='13'>" << kit->name << (human ? " (you)" : "")
      << "</text>\n";
  }
  std::string mode = brain ? Crew::modeName(brain->mode()) : "classic";
  f << "<text x='10' y='" << viewH * scale + 21 << "' fill='#cfd3da' "
    << "font-size='15'>" << title << " | crew: " << mode << "</text>\n";
  f << "</svg>\n";
}

int runPackTrials(const Options& opts, unsigned seed, int pulls) {
  Simulation sim(opts.mapPath, seed);
  std::string crew = opts.botList == "Suds,Gravon,Isaac,Zephyr"
                         ? "Volgore,Isaac,Mina,Zephyr"
                         : opts.botList;
  std::stringstream names(crew);
  std::string name;
  while (std::getline(names, name, ',')) {
    if (characterIdByName(name) == 0) {
      std::fprintf(stderr, "unknown or unplayable character: %s\n",
                   name.c_str());
      return 2;
    }
    sim.addBot(name);
  }
  if (!opts.idle.empty()) sim.setIdle(opts.idle);
  if (!applyCrewOptions(sim, opts)) return 2;
  if (!opts.idle.empty()) {
    if (opts.botList.find(opts.idle) == std::string::npos) {
      std::fprintf(stderr, "--idle %s is not in --bots\n", opts.idle.c_str());
      return 2;
    }
    sim.setIdle(opts.idle);
  }
  for (const auto& [pname, skill] : opts.pilotSkills) {
    if (!sim.setPilotSkill(pname, skill)) {
      std::fprintf(stderr, "--pilot %s is not in --bots\n", pname.c_str());
      return 2;
    }
  }
  for (const auto& [pname, build] : opts.presets) {
    if (!sim.setPreset(pname, build)) {
      std::fprintf(stderr, "--preset %s is not in --bots\n", pname.c_str());
      return 2;
    }
  }
  for (const std::string& pname : opts.bare) {
    if (!sim.setBare(pname)) {
      std::fprintf(stderr, "--bare %s is not in --bots\n", pname.c_str());
      return 2;
    }
  }
  if (opts.god) sim.setGodMode();
  if (opts.suits) sim.setFullSuits();
  MatchDirector& director = *sim.game().getMatchDirector();
  EnemySystem& enemies = *sim.game().getEnemySystem();
  AbilitySystem& abilities = *sim.game().getAbilitySystem();
  enemies.setDamageMultiplier(opts.enemyDamage);
  enemies.setWoundRules(opts.wound);
  abilities.setPlayerHealingEnabled(opts.partyHealing);
  abilities.setPreventedScoring(opts.preventedShare, opts.saveScore,
                                opts.controlShare);
  sim.game().getEffectManager()->setPlayerHealingEnabled(opts.partyHealing);
  director.setQuestionsEnabled(false);

  // Into the first round.
  for (int t = 0; t < 60 * 120 && director.phase() != Arena::MatchPhase::Round;
       t++) {
    sim.step();
  }
  if (director.phase() != Arena::MatchPhase::Round) {
    std::fprintf(stderr, "never reached a round\n");
    return 1;
  }

  auto nameOf = [&](uint32_t id) -> std::string {
    for (const Bot& b : sim.allBots()) {
      if (b.id == id) return b.name;
    }
    return "?";
  };
  auto isDefender = [&](uint32_t id) {
    auto& players = sim.game().getPlayers();
    auto it = players.find(id);
    return it != players.end() &&
           abilities.isArchetype(it->second, Arena::Archetype::Defender);
  };

  std::vector<PullResult> results;
  std::mt19937 dirRng(seed);
  // How the CPUs move and stand (crew brain spike).
  const uint32_t humanId = sim.human();
  long approachTicks = 0, congaTicks = 0;  // CPU-ticks walking to a pack
  long fightTicks = 0, frontTicks = 0;     // non-tank hero-ticks in a fight
  long offTicks = 0, offInMelee = 0;       // ranged / healer ticks in a fight
  // Casts per hero per slot (a cooldown that jumps up), and Volgore's red.
  std::map<std::string, std::array<int, Arena::SLOT_COUNT>> casts;
  std::map<uint32_t, std::array<float, Arena::SLOT_COUNT>> lastCd;
  int redEntered = 0, redSurvived = 0;
  std::map<uint32_t, float> lastGcd;
  std::map<std::string, int> gcdCasts;
  float volgorePainSum = 0.0f, volgorePainTicks = 0.0f;
  std::map<uint32_t, bool> wasRed;
  for (int pull = 0; pull < pulls; pull++) {
    float angle = std::uniform_real_distribution<float>(0.0f, 6.283f)(dirRng);
    // --camp: further out, and it waits to be pulled (as camps do in a
    // round) instead of coming for the crew the moment it appears.
    const float out = opts.camp ? 1000.0f : 650.0f;
    float px = sim.game().getShipX() + std::cos(angle) * out;
    float py = sim.game().getShipY() + std::sin(angle) * out;
    abilities.clampToWorld(px, py);
    // The pull is what the trial spawns: map camps have pack roles too
    // (an elite grunt is a Brute), so take only the new enemies.
    std::set<uint32_t> before;
    for (auto& [id, e] : enemies.getEnemies()) before.insert(id);
    director.startPackTrial(px, py, true);
    abilities.openingDamage = 0.0f;
    std::vector<uint32_t> pack;
    for (auto& [id, e] : enemies.getEnemies()) {
      if (e.state != EnemyState::Dead && !before.count(id)) pack.push_back(id);
    }
    // Trials never bank scrap; a full load would send heroes home for good.
    for (auto& [id, p] : sim.game().getPlayers()) p.scrapCarried = 0;
    if (opts.camp) {
      for (uint32_t id : pack) {
        Enemy* e = enemies.find(id);
        e->campGuard = true;
        e->homeX = e->x;
        e->homeY = e->y;
        e->targetPlayerId = 0;
      }
    }
    PullResult r;
    std::map<uint32_t, float> lastHealth;
    std::map<uint32_t, bool> wasDead;
    for (auto& [id, p] : sim.game().getPlayers()) {
      lastHealth[id] = p.health;
      wasDead[id] = false;
    }
    const int maxTicks = 60 * 120;
    int t = 0;
    for (; t < maxTicks; t++) {
      sim.step();
      {
        auto& players = sim.game().getPlayers();
        bool engagedNow = false;
        for (uint32_t id : pack) {
          Enemy* e = enemies.find(id);
          if (!e || e->state == EnemyState::Dead || e->targetPlayerId == 0) {
            continue;
          }
          engagedNow = true;
          if (r.openTick < 0) {
            r.openTick = t;
            r.openedBy = e->targetPlayerId;
            if (std::getenv("GAMBIT_SIM_DEBUG")) {
              std::printf(
                  "  pull %d opened at %.2fs on %s by %s; crew mode %s:",
                  pull + 1, t / 60.0f, nameOf(r.openedBy).c_str(),
                  Arena::enemyDef(e->type).name,
                  sim.crewBrain() ? Crew::modeName(sim.crewBrain()->mode())
                                  : "classic");
              for (auto& [pid, p] : players) {
                if (p.characterId == 0) continue;
                std::printf(" %s %.0f", nameOf(pid).c_str(),
                            std::hypot(p.x - e->x, p.y - e->y));
              }
              std::printf("\n");
            }
          }
        }
        for (auto& [id, p] : players) {
          if (p.characterId == 0 || p.isDead()) continue;
          if (!engagedNow) {
            const float speed = std::hypot(p.vx, p.vy);
            if (id == humanId || speed < 60.0f) continue;
            approachTicks++;
            // Single file: another hero right ahead, on the line it walks.
            for (auto& [qid, q] : players) {
              if (qid == id || q.characterId == 0 || q.isDead()) continue;
              const float dx = q.x - p.x, dy = q.y - p.y;
              const float d = std::hypot(dx, dy);
              if (d > 1.0f && d < 110.0f &&
                  (dx * p.vx + dy * p.vy) / (d * speed) > 0.9f) {
                congaTicks++;
                break;
              }
            }
            continue;
          }
          if (isDefender(id)) continue;
          fightTicks++;
          bool front = false, melee = false;
          for (uint32_t eid : pack) {
            Enemy* e = enemies.find(eid);
            if (!e || e->state == EnemyState::Dead) continue;
            front = front || inFrontArc(p, *e, players);
            melee = melee ||
                    std::hypot(p.x - e->x, p.y - e->y) < e->radius + 100.0f;
          }
          if (front) frontTicks++;
          if (standsOff(p)) {
            offTicks++;
            if (melee) offInMelee++;
          }
        }
        if (!opts.snapshot.empty() && pull < 2) {
          const std::string base =
              opts.snapshot + "/pull" + std::to_string(pull + 1);
          if (t == 80 && !engagedNow) {
            writeSnapshot(
                sim, base + "_approach.svg",
                "pull " + std::to_string(pull + 1) + ", walking to the pack");
          }
          if (r.openTick >= 0 && t == r.openTick + 240) {
            writeSnapshot(
                sim, base + "_fight.svg",
                "pull " + std::to_string(pull + 1) + ", 4 s into the fight");
          }
        }
      }
      int alive = 0;
      for (uint32_t id : pack) {
        Enemy* e = enemies.find(id);
        if (!e || e->state == EnemyState::Dead) continue;
        alive++;
        if (e->packRole == Arena::PackRole::Brute && e->targetPlayerId != 0) {
          r.bruteTicks += 1.0f;
          r.bruteOn[nameOf(e->targetPlayerId)] += 1.0f;
          if (isDefender(e->targetPlayerId)) r.bruteOnDefender += 1.0f;
        }
      }
      int heroesUp = 0;
      for (auto& [id, p] : sim.game().getPlayers()) {
        if (p.characterId == 0) continue;
        auto& cds = lastCd[id];
        for (int s = 0; s < Arena::SLOT_COUNT; s++) {
          if (p.cooldownMs[s] > cds[s] + 50.0f) casts[nameOf(id)][s]++;
          cds[s] = p.cooldownMs[s];
        }
        // Spells with only the global cooldown show up as it restarting.
        if (p.gcdMs > lastGcd[id] + 50.0f) gcdCasts[nameOf(id)]++;
        lastGcd[id] = p.gcdMs;
        if (p.characterId == Arena::CharacterId::Volgore && p.isAlive()) {
          bool red = p.kitY > 0.0f;
          if (red && !wasRed[id]) redEntered++;
          if (!red && wasRed[id] && p.isAlive()) redSurvived++;
          wasRed[id] = red;
          volgorePainSum += p.resource / 255.0f;
          volgorePainTicks += 1.0f;
        }
        float drop = lastHealth[id] - p.health;
        if (drop > 0.0f && !wasDead[id]) r.lost[nameOf(id)] += drop;
        lastHealth[id] = p.health;
        if (p.isDead() && !wasDead[id]) r.died[nameOf(id)]++;
        wasDead[id] = p.isDead();
        if (!p.isDead()) heroesUp++;
      }
      if (alive == 0) {
        r.cleared = true;
        break;
      }
      if (heroesUp == 0) {
        r.wiped = true;
        break;
      }
    }
    r.seconds = t / 60.0f;
    EnemySystem::PackStats& ps = enemies.packStats();
    r.volleysStarted = ps.volleysStarted;
    r.volleysInterrupted = ps.volleysInterrupted;
    r.volleysLanded = ps.volleysLanded;
    r.heavyBlows = ps.heavyBlows;
    r.heavyStarted = ps.heavyStarted;
    r.heavyOnDefender =
        ps.heavyBlowDamage[static_cast<int>(Arena::Archetype::Defender)];
    for (int a = 0; a < 4; a++) {
      if (a != static_cast<int>(Arena::Archetype::Defender)) {
        r.heavyOnOthers += ps.heavyBlowDamage[a];
      }
    }
    for (auto& [pid, n] : ps.interruptsBy) r.interrupts[nameOf(pid)] += n;
    r.opening = abilities.openingDamage;
    if (!opts.quiet) {
      std::printf(
          "pull %d: %s in %.1fs, deaths %d, volleys %d/%d/%d "
          "(started/kicked/landed)\n",
          pull + 1, r.cleared ? "CLEARED" : (r.wiped ? "WIPED" : "TIMED OUT"),
          r.seconds,
          [&] {
            int d = 0;
            for (auto& [n, c] : r.died) d += c;
            return d;
          }(),
          r.volleysStarted, r.volleysInterrupted, r.volleysLanded);
    }
    results.push_back(r);
  }

  // Summary.
  int cleared = 0, wiped = 0;
  float secs = 0.0f, onDef = 0.0f, bruteTicks = 0.0f, heavyDef = 0.0f,
        heavyOther = 0.0f, opening = 0.0f;
  int vs = 0, vk = 0, vl = 0, heavy = 0, heavyStarts = 0;
  std::map<std::string, float> lost, bruteOn;
  std::map<std::string, int> died, kicks;
  for (const PullResult& r : results) {
    cleared += r.cleared;
    wiped += r.wiped;
    if (r.cleared) secs += r.seconds;
    onDef += r.bruteOnDefender;
    bruteTicks += r.bruteTicks;
    vs += r.volleysStarted;
    vk += r.volleysInterrupted;
    vl += r.volleysLanded;
    heavy += r.heavyBlows;
    heavyStarts += r.heavyStarted;
    heavyDef += r.heavyOnDefender;
    heavyOther += r.heavyOnOthers;
    opening += r.opening;
    for (auto& [n, v] : r.lost) lost[n] += v;
    for (auto& [n, v] : r.bruteOn) bruteOn[n] += v;
    for (auto& [n, v] : r.died) died[n] += v;
    for (auto& [n, v] : r.interrupts) kicks[n] += v;
  }
  int n = static_cast<int>(results.size());
  int opened = 0, tankOpened = 0;
  for (const PullResult& r : results) {
    if (r.openTick < 0) continue;
    opened++;
    if (isDefender(r.openedBy)) tankOpened++;
  }
  std::printf("\nMythic+ pack trial: %d pulls, crew %s (seed %u)%s%s\n", n,
              crew.c_str(), seed, opts.brain ? ", crew brain" : ", classic",
              humanId ? (", human " + opts.human).c_str() : "");
  std::printf(
      "  crew: single file %.0f%% of CPU walking; tank opened %d of "
      "%d pulls; non-tanks in a front arc %.0f%% of fight time; "
      "ranged/healer in melee %.0f%%\n",
      approachTicks ? 100.0 * congaTicks / approachTicks : 0.0, tankOpened,
      opened, fightTicks ? 100.0 * frontTicks / fightTicks : 0.0,
      offTicks ? 100.0 * offInMelee / offTicks : 0.0);
  std::printf("  cleared %d, wiped %d, timed out %d; mean clear %.1fs\n",
              cleared, wiped, n - cleared - wiped,
              cleared ? secs / cleared : 0.0f);
  std::printf("  brutes on the Defender %.0f%% of their time\n",
              bruteTicks > 0 ? 100.0f * onDef / bruteTicks : 0.0f);
  std::printf(
      "  crushing blows %d wound up, %d hit: %.0f damage on the "
      "Defender, %.0f on others\n",
      heavyStarts, heavy, heavyDef, heavyOther);
  std::printf("  volleys %d started, %d interrupted, %d landed\n", vs, vk, vl);
  std::printf("  Striker opening bonus %.0f damage a pull\n",
              n ? opening / n : 0.0f);
  std::printf("  %-10s %12s %8s %10s %10s\n", "hero", "lost/pull", "deaths",
              "interrupts", "brutes on");
  std::printf(
      "  Volgore: mean pain %.0f%%, into the red %d times, survived %d\n",
      volgorePainTicks > 0 ? 100.0f * volgorePainSum / volgorePainTicks : 0.0f,
      redEntered, redSurvived);
  for (const Bot& b : sim.allBots()) {
    if (gcdCasts[b.name] > 0) {
      std::printf("  %s: %.1f global-cooldown casts a pull\n", b.name.c_str(),
                  n ? gcdCasts[b.name] / static_cast<float>(n) : 0.0f);
    }
  }
  std::printf("  casts per pull (slots 0-14):\n");
  for (const Bot& b : sim.allBots()) {
    std::printf("    %-10s", b.name.c_str());
    for (int s = 0; s < Arena::SLOT_COUNT; s++) {
      std::printf(" %5.1f",
                  n ? casts[b.name][s] / static_cast<float>(n) : 0.0f);
    }
    std::printf("\n");
  }
  for (const Bot& b : sim.allBots()) {
    std::printf("  %-10s %12.0f %8d %10d %9.0f%%\n", b.name.c_str(),
                n ? lost[b.name] / n : 0.0f, died[b.name], kicks[b.name],
                bruteTicks > 0 ? 100.0f * bruteOn[b.name] / bruteTicks : 0.0f);
  }
  return 0;
}

// ---------------------------------------------------------------------------
// --instance (docs/design/INSTANCE_0.md): the planned route of Instance 0
// (segments 1 to 3), pull by pull. Before each pull the crew is set down
// 12 m short of it (walks are accepted for now), healed and with cooldowns
// ready, as if they had walked and drunk; then the bots fight. Reports the
// trash-feel measures: rotation cycles before the first death, interrupts
// against casts that got through, deaths, healer spikes, time on the tank.
// ---------------------------------------------------------------------------
int runInstanceRoute(const Options& opts, unsigned seed,
                     std::map<std::string, double>* summary);

// --instance --seeds N: the route on N seeds, every headline number as a
// mean with its 95% confidence interval. One run is one sample: a small
// change can move a pull by half a minute, so judge tuning on these.
int runRouteBatch(Options opts, unsigned seed, int seeds) {
  opts.quiet = true;
  opts.batch = true;
  std::map<std::string, std::vector<double>> values;
  std::vector<std::string> keys;  // in first-seen order
  int failures = 0;
  double wall = 0.0;
  for (int k = 0; k < seeds; k++) {
    EventBus::instance().clear();
    std::map<std::string, double> one;
    const unsigned s = seed + static_cast<unsigned>(k);
    const auto seedStart = std::chrono::steady_clock::now();
    const int rc = runInstanceRoute(opts, s, &one);
    const double took = std::chrono::duration<double>(
                            std::chrono::steady_clock::now() - seedStart)
                            .count();
    wall += took;
    if (rc != 0) {
      std::fprintf(stderr, "seed %u: %s\n", s,
                   rc == 3   ? "LEDGER OUT OF BALANCE"
                   : rc == 4 ? "WALK FAILED (dead end or stuck)"
                             : "run failed");
      failures++;
    }
    for (const auto& [key, v] : one) {
      if (!values.count(key)) keys.push_back(key);
      values[key].push_back(v);
    }
    std::fprintf(
        stderr, "seed %u (%d/%d) done in %.1f s%s\n", s, k + 1, seeds, took,
        one.count("run won") && one["run won"] > 0.5 ? "" : " (not won)");
  }
  std::fprintf(stderr, "%d seeds in %.0f s (%.1f s per seed)\n", seeds, wall,
               wall / std::max(1, seeds));
  // Two-sided 95% t quantiles by degrees of freedom (1..30, then normal).
  auto tq = [](size_t df) {
    static const double T[] = {
        12.71, 4.303, 3.182, 2.776, 2.571, 2.447, 2.365, 2.306, 2.262, 2.228,
        2.201, 2.179, 2.160, 2.145, 2.131, 2.120, 2.110, 2.101, 2.093, 2.086,
        2.080, 2.074, 2.069, 2.064, 2.060, 2.056, 2.052, 2.048, 2.045, 2.042};
    return df >= 1 && df <= 30 ? T[df - 1] : 1.96;
  };
  struct Stat {
    double mean = 0, sd = 0, ci = 0, lo = 0, hi = 0;
  };
  auto stat = [&](const std::vector<double>& v) {
    Stat st;
    const size_t n = v.size();
    for (double x : v) st.mean += x;
    st.mean /= std::max<size_t>(1, n);
    for (double x : v) st.sd += (x - st.mean) * (x - st.mean);
    st.sd = n > 1 ? std::sqrt(st.sd / (n - 1)) : 0.0;
    st.ci = n > 1 ? tq(n - 1) * st.sd / std::sqrt(static_cast<double>(n)) : 0.0;
    st.lo = *std::min_element(v.begin(), v.end());
    st.hi = *std::max_element(v.begin(), v.end());
    return st;
  };
  std::sort(keys.begin(), keys.end());
  // A cause of lost health that never came in a seed is 0 there, not absent.
  for (const std::string& k : keys) {
    if (k.rfind("health lost: ", 0) != 0) continue;
    while (static_cast<int>(values[k].size()) < seeds - failures) {
      values[k].push_back(0.0);
    }
  }
  // The headline: what a balance pass reads first.
  {
    auto sum = [&](const std::string& k) {
      double t = 0;
      for (double x : values[k]) t += x;
      return t;
    };
    auto mean = [&](const std::string& k) {
      return values[k].empty() ? 0.0 : sum(k) / values[k].size();
    };
    std::printf("\nHeadline (%d seeds, %u..%u, %s):\n", seeds, seed,
                seed + static_cast<unsigned>(seeds) - 1, opts.botList.c_str());
    std::printf(
        "  runs won %.0f / %d (%.0f%%); pulls cleared %.1f of %.0f; "
        "wipes %.0f; deaths per run %.2f; battle rezzes per run %.2f\n",
        sum("run won"), seeds, 100.0 * mean("run won"), mean("pulls cleared"),
        mean("pulls in route"), sum("wipes"), mean("deaths"),
        mean("battle rezzes used"));
    std::printf("  wipes by step:");
    bool any = false;
    for (int k = 1; k <= static_cast<int>(mean("pulls in route")); k++) {
      const double n = sum("wiped at step " + std::to_string(k));
      if (n > 0) {
        std::printf(" step %d x%.0f", k, n);
        any = true;
      }
    }
    std::printf("%s\n", any ? "" : " none");
    std::printf(
        "  seconds per pull (first attempt, mean over seeds that reached it):");
    for (int k = 1; k <= static_cast<int>(mean("pulls in route")); k++) {
      const std::string key = "pull " + std::to_string(k) + " seconds";
      if (!values[key].empty()) std::printf(" %d:%.0f", k, mean(key));
    }
    std::printf(
        "\n  dead time %.1f%% of fight time; health lost %.0f per run\n",
        mean("dead time %"), mean("health lost"));
    {
      double kit = 0, dot = 0, hits = 0;
      std::vector<std::pair<double, std::string>> causes;
      for (const std::string& k : keys) {
        if (k.rfind("health lost: ", 0) != 0) continue;
        const double v = mean(k);
        const std::string name = k.substr(13);
        if (name.find("(kit health costs)") != std::string::npos)
          kit += v;
        else if (name.find("(Wound / Poison ticks)") != std::string::npos)
          dot += v;
        else
          hits += v;
        causes.push_back({v, name});
      }
      std::printf(
          "  health lost per run: enemy hits and mechanics %.0f, Wound/Poison "
          "ticks %.0f, kit costs %.0f (Volgore's bleed: spent on purpose)\n",
          hits, dot, kit);
      std::printf(
          "  top causes (mean per run, '<mob>: <mechanic>' or '<mob> "
          "(<cause>)'):");
      std::sort(causes.rbegin(), causes.rend());
      int shown = 0;
      for (const auto& [v, name] : causes) {
        if (v < 1.0 || shown++ >= 12) break;
        std::printf(" %s %.0f;", name.c_str(), v);
      }
    }
    std::printf("\n  kill time by enemy (s from pull start):");
    for (const std::string& k : keys) {
      if (k.rfind("kill s ", 0) == 0) {
        std::printf(" %s %.0f;", k.substr(7, k.find(" (") - 7).c_str(),
                    mean(k));
      }
    }
    std::printf("\n");
    std::printf("  %-10s %9s %9s %9s %9s %9s\n", "hero", "DPS", "HPS", "damage",
                "healing", "score");
    std::printf(
        "  (per hero below: prevented points, CC points, saves, rating, "
        "top-by-raw and top-by-rating runs)\n");
    std::stringstream hs(opts.botList);
    std::string hn;
    while (std::getline(hs, hn, ',')) {
      std::printf(
          "  %-10s %9.0f %9.0f %9.0f %9.0f %9.0f   prevented %.0f, taken/s "
          "%.1f\n",
          hn.c_str(), mean(hn + " DPS"), mean(hn + " HPS"),
          mean(hn + " damage total"), mean(hn + " healing total"),
          mean(hn + " score"), mean(hn + " damage prevented total"),
          mean(hn + " taken /s"));
      std::printf(
          "  %-10s   points: prevented %.0f, CC %.0f, saves %.2f; rating "
          "%.0f%%; top raw %.0f/%d, top rating %.0f/%d\n",
          "", mean(hn + " prevented points"), mean(hn + " cc points"),
          mean(hn + " saves"), mean(hn + " rating"), sum(hn + " top raw"),
          seeds, sum(hn + " top rating"), seeds);
    }
  }
  std::printf("\nInstance route batch: %d seeds (%u..%u)%s\n", seeds, seed,
              seed + static_cast<unsigned>(seeds) - 1,
              opts.brain ? ", crew brain" : ", classic");
  std::printf("  %-34s %10s %10s %10s %10s %10s\n", "metric", "mean", "+/- 95%",
              "sd", "min", "max");
  for (const std::string& key : keys) {
    const Stat st = stat(values[key]);
    std::printf("  %-34s %10.1f %10.1f %10.1f %10.1f %10.1f\n", key.c_str(),
                st.mean, st.ci, st.sd, st.lo, st.hi);
  }
  std::printf(
      "  (+/- 95%%: half-width of the 95%% confidence interval of the "
      "mean; a change smaller than it is noise)\n");
  if (!opts.metrics.empty()) {
    FILE* f = std::fopen(opts.metrics.c_str(), "w");
    if (!f) return 1;
    std::fprintf(f,
                 "{\"batch\": true, \"firstSeed\": %u, \"seeds\": %d, "
                 "\"metrics\": {",
                 seed, seeds);
    for (size_t i = 0; i < keys.size(); i++) {
      const Stat st = stat(values[keys[i]]);
      std::fprintf(f,
                   "%s\n  \"%s\": {\"mean\": %.4f, \"ci95\": %.4f, "
                   "\"sd\": %.4f, \"min\": %.4f, \"max\": %.4f, \"values\": [",
                   i ? "," : "", keys[i].c_str(), st.mean, st.ci, st.sd, st.lo,
                   st.hi);
      const auto& v = values[keys[i]];
      for (size_t j = 0; j < v.size(); j++) {
        std::fprintf(f, "%s%.4f", j ? ", " : "", v[j]);
      }
      std::fprintf(f, "]}");
    }
    std::fprintf(f, "\n}}\n");
    std::fclose(f);
    std::printf("  batch written to %s (each seed's run beside it)\n",
                opts.metrics.c_str());
  }
  return failures == 0 ? 0 : 1;
}

// The metrics file for one seed of a --seeds batch: out.json -> out.seed7.json.
std::string seedPath(const std::string& path, unsigned seed) {
  const std::string tag = ".seed" + std::to_string(seed);
  const size_t dot = path.rfind(".json");
  if (dot == std::string::npos) return path + tag;
  return path.substr(0, dot) + tag + path.substr(dot);
}

// Debuffs Isaac has cleansed so far: Mending cast on an ally, Kindle
// spreading a banked Mending, and Mending's pulse (his kit counters).
float isaacCleanses(const AbilitySystem::Ledger& L) {
  float n = 0.0f;
  for (const char* key :
       {"mending.cleansed", "kindle.cleansed", "mending.pulseCleansed"}) {
    auto k = L.kit.find(key);
    if (k != L.kit.end()) n += k->second;
  }
  return n;
}

int runInstanceRoute(const Options& opts, unsigned seed,
                     std::map<std::string, double>* summary = nullptr) {
  Simulation sim(opts.mapPath, seed);
  const std::string crew = opts.botList;
  std::stringstream names(crew);
  std::string name;
  while (std::getline(names, name, ',')) {
    if (characterIdByName(name) == 0) {
      std::fprintf(stderr, "unknown or unplayable character: %s\n",
                   name.c_str());
      return 2;
    }
    sim.addBot(name);
  }
  if (!applyCrewOptions(sim, opts)) return 2;
  if (!opts.sfxLog.empty() && !sim.openSfxLog(opts.sfxLog, opts.sfxListener)) {
    std::fprintf(stderr, "--sfx-log: cannot open log or find listener\n");
    return 2;
  }
  // --god with --walk: the walk check of the route alone (no wipes).
  if (!opts.idle.empty()) {
    if (opts.botList.find(opts.idle) == std::string::npos) {
      std::fprintf(stderr, "--idle %s is not in --bots\n", opts.idle.c_str());
      return 2;
    }
    sim.setIdle(opts.idle);
  }
  for (const auto& [pname, skill] : opts.pilotSkills) {
    if (!sim.setPilotSkill(pname, skill)) {
      std::fprintf(stderr, "--pilot %s is not in --bots\n", pname.c_str());
      return 2;
    }
  }
  for (const auto& [pname, build] : opts.presets) {
    if (!sim.setPreset(pname, build)) {
      std::fprintf(stderr, "--preset %s is not in --bots\n", pname.c_str());
      return 2;
    }
  }
  for (const std::string& pname : opts.bare) {
    if (!sim.setBare(pname)) {
      std::fprintf(stderr, "--bare %s is not in --bots\n", pname.c_str());
      return 2;
    }
  }
  if (opts.god) sim.setGodMode();
  if (opts.suits) sim.setFullSuits();
  MatchDirector& director = *sim.game().getMatchDirector();
  EnemySystem& enemies = *sim.game().getEnemySystem();
  AbilitySystem& abilities = *sim.game().getAbilitySystem();
  enemies.setDamageMultiplier(opts.enemyDamage);
  enemies.setWoundRules(opts.wound);
  abilities.setPlayerHealingEnabled(opts.partyHealing);
  abilities.setPreventedScoring(opts.preventedShare, opts.saveScore,
                                opts.controlShare);
  sim.game().getEffectManager()->setPlayerHealingEnabled(opts.partyHealing);
  director.setQuestionsEnabled(false);
  for (int t = 0; t < 60 * 120 && director.phase() != Arena::MatchPhase::Round;
       t++) {
    sim.step();
  }
  if (director.phase() != Arena::MatchPhase::Round) {
    std::fprintf(stderr, "never reached the run\n");
    return 1;
  }
  // Eggs are the map's Hatchlings and nothing else (a Bleeder once fell
  // through into the egg case).
  int eggs = 0;
  for (const auto& [id, e] : enemies.getEnemies()) {
    if (!e.egg) continue;
    eggs++;
    if (e.mob != Arena::InstanceMob::Hatchling) {
      std::fprintf(stderr, "an egg that is not a Hatchling (mob %d)\n",
                   static_cast<int>(e.mob));
      return 1;
    }
  }
  if (eggs != 14) {
    std::fprintf(stderr, "%d eggs at the start, not the map's 14\n", eggs);
    return 1;
  }
  auto nameOf = [&](uint32_t id) -> std::string {
    for (const Bot& b : sim.allBots()) {
      if (b.id == id) return b.name;
    }
    return "?";
  };
  auto& players = sim.game().getPlayers();
  auto archetypeOf = [&](uint32_t id, Arena::Archetype a) {
    auto it = players.find(id);
    return it != players.end() && abilities.isArchetype(it->second, a);
  };
  int lastPull = 0;
  for (const auto& [id, e] : enemies.getEnemies())
    lastPull = std::max(lastPull, e.pull);
  const CollisionSystem* solid = abilities.collisionSystem();
  const float shipX = sim.game().getShipX(), shipY = sim.game().getShipY();

  struct PullReport {
    int pull = 0, attempt = 0;
    bool cleared = false, wiped = false;
    float seconds = 0, firstDeath = -1, firstHeroDown = -1;
    int mobs = 0, extra = 0, heroDeaths = 0;
    float cyclesMedian = 0;
    int castsStarted = 0, castsKicked = 0, castsLanded = 0;
    float tankShare = 0, spike2s = 0;
    int specials = 0;
    float dealt = 0;
    int regroups = 0;  // the harness set the crew back on the fight
  };
  std::vector<PullReport> reports;
  struct HeroLoops {
    std::vector<float> after;  // loops after the opener, before the first kill
    int opened = 0;            // pulls where the opener finished before it
    int big = 0;               // big loops (Big One, a burn) before it
    float busy = 0.0f;         // share of the pull on the GCD or casting
    int pulls = 0;
    bool priority = false;
    float full = 0.0f, wind = 0.0f;  // Zephyr: at 4 Static, Tailwind up
    int squalls = 0, gales = 0, burns = 0;
  };
  std::map<std::string, HeroLoops> loopsByHero;
  SimMetrics::Run metrics(abilities, enemies, players);
  // Every press names the pilot rule that made it (the brain's trace).
  if (CrewBrain* brain = sim.crewBrain()) {
    metrics.ruleOf = [brain](uint32_t id) -> std::pair<std::string, int> {
      auto it = brain->traces().find(id);
      if (it == brain->traces().end()) return {"", -1};
      return {it->second.lastCast, it->second.lastSlot};
    };
  }
  // Wade's pilot says what it tried and why it held back.
  metrics.pilotCounts = [&sim](uint32_t id) {
    std::map<std::string, float> out;
    for (const Bot& b : sim.allBots()) {
      if (b.id != id || b.characterId != Arena::CharacterId::Wade) continue;
      const WadePilot::Log& log = b.pilot.wadePilot().log();
      for (size_t i = 0; i < log.whyMs.size(); i++) {
        out[std::string("pilot.why.") +
            WadePilot::whyName(static_cast<WadePilot::Why>(i))] =
            log.whyMs[i] / 1000.0f;
      }
      for (size_t i = 0; i < log.callDrops.size(); i++) {
        const std::string name =
            WadePilot::dropName(static_cast<WadePilot::Drop>(i));
        out["pilot.callDropped." + name] = log.callDrops[i];
        out["pilot.comboDropped." + name] = log.comboDrops[i];
      }
      out["pilot.callsTried"] = log.callsTried;
      out["pilot.callsDone"] = log.callsDone;
      out["pilot.combosTried"] = log.combosTried;
      out["pilot.combosDone"] = log.combosDone;
      out["pilot.presses"] = log.presses;
      out["pilot.thrown"] = log.thrown;
      out["pilot.refused"] = log.refused;
      out["pilot.miscounted"] = log.miscounted;
    }
    return out;
  };
  for (auto& [id, p] : players) {
    if (p.characterId != 0) metrics.addHero(id, nameOf(id));
  }

  // The route's steps: each planned pull's trash, then its boss (a boss
  // shares its pull number on the map; the sim fights it as its own step,
  // numbered after the pull, so segment 1's Iron Juggernaut is step 6).
  struct Step {
    int mapPull = 0;
    bool boss = false;
  };
  std::vector<Step> steps;
  for (int p = 1; p <= lastPull; p++) {
    steps.push_back({p, false});
    for (const auto& [id, e] : enemies.getEnemies()) {
      if (e.pull == p && e.isBoss()) {
        steps.push_back({p, true});
        break;
      }
    }
  }
  // The boss's beats on the timeline (Salvage, Refit, Breached...).
  enemies.onBossEvent = [&metrics](const Enemy&, const char* what,
                                   const std::string& detail) {
    metrics.bossEvent(what, detail);
  };
  if (summary) {
    for (const Step& st : steps) {
      if (st.boss) {
        (*summary)["boss reached"] = 0.0;
        (*summary)["boss killed"] = 0.0;
      }
    }
  }
  // --walk: the living crew walks to (gx, gy) on the game's grid paths
  // (PathFinder.h, the click-to-move walk) through whatever doors are open.
  // A path that cannot get there is a dead end; a hero that stops gaining
  // on its next waypoint for 3 s is stuck. A pull that comes to the crew on
  // the way ends the walk early (the fight starts where they are).
  int walkFailures = 0;
  float walkedMetres = 0.0f, walkedSeconds = 0.0f;
  // Paths keep a body's width of room from walls: the planner samples its
  // straight legs every 20 px and the server's body check is five points,
  // so a tight leg can graze a tile corner the server then blocks.
  constexpr float WALK_CLEARANCE = Config::Player::RADIUS + 12.0f;
  constexpr int WALK_REPLANS = 3;
  int walkReplans = 0;
  auto walkCrewTo = [&](float gx, float gy, const std::string& what) -> bool {
    const WalkBlocker blocker(solid, WALK_CLEARANCE);
    const Path::BlockedFn blocked = [&blocker](float x, float y) {
      return blocker(x, y);
    };
    sim.walks.clear();
    auto body = std::make_shared<WalkBlocker>(solid, Config::Player::RADIUS);
    const Path::BlockedFn bodyBlocked = [body](float x, float y) {
      return (*body)(x, y);
    };
    int slot = 0;
    for (auto& [id, p] : players) {
      if (p.characterId == 0 || p.isDead()) continue;
      const float tx = gx + (slot % 2) * 60.0f - 30.0f;
      const float ty = gy + (slot / 2) * 60.0f - 30.0f;
      slot++;
      std::vector<Path::Point> pts =
          Path::find(p.x, p.y, tx, ty, blocked, 40.0f, 600000);
      const float shortBy =
          pts.empty() ? std::hypot(tx - p.x, ty - p.y)
                      : std::hypot(tx - pts.back().x, ty - pts.back().y);
      if (pts.empty() || shortBy > 120.0f) {
        std::printf(
            "walk to %s: DEAD END for %s, the path ends %.0f m short "
            "(from %.0f, %.0f)\n",
            what.c_str(), nameOf(id).c_str(), shortBy / 55.0f, p.x, p.y);
        walkFailures++;
        sim.walks.clear();
        return false;
      }
      Simulation::Walk w;
      w.body = bodyBlocked;
      w.pts = std::move(pts);
      w.goalX = tx;
      w.goalY = ty;
      w.lastX = p.x;
      w.lastY = p.y;
      sim.walks[id] = std::move(w);
    }
    // The tank leads, as a crew walks into a pull: no one gets more than
    // 2 m ahead of it along their path (else the first pack meets whoever
    // is fastest, often the healer).
    uint32_t leadId = 0;
    for (auto& [id, w] : sim.walks) {
      if (archetypeOf(id, Arena::Archetype::Defender)) leadId = id;
    }
    auto pathLeft = [&](const Simulation::Walk& w, const Player& p) {
      if (w.next >= w.pts.size()) return 0.0f;
      float left = std::hypot(w.pts[w.next].x - p.x, w.pts[w.next].y - p.y);
      for (size_t i = w.next + 1; i < w.pts.size(); i++) {
        left += std::hypot(w.pts[i].x - w.pts[i - 1].x,
                           w.pts[i].y - w.pts[i - 1].y);
      }
      return left;
    };
    int t = 0;
    bool engaged = false;
    for (; t < 60 * 240; t++) {
      const bool lead = leadId && sim.walks.count(leadId) &&
                        !players.at(leadId).isDead() &&
                        !sim.walks.at(leadId).done;
      const float leadLeft =
          lead ? pathLeft(sim.walks.at(leadId), players.at(leadId)) : 0.0f;
      for (auto& [id, w] : sim.walks) {
        w.hold = lead && id != leadId &&
                 pathLeft(w, players.at(id)) < leadLeft - 110.0f;
      }
      sim.step();
      metrics.step();
      bool all = true;
      for (auto& [id, w] : sim.walks) {
        if (w.stuck && w.replans < WALK_REPLANS) {
          // A player whose walk stalls clicks again: plan anew from here.
          const Player& p = players.at(id);
          std::vector<Path::Point> again =
              Path::find(p.x, p.y, w.goalX, w.goalY, blocked, 40.0f, 600000);
          if (!again.empty()) {
            w.pts = std::move(again);
            w.next = 0;
            w.best = 1e9f;
            w.stalled = 0;
            w.stuck = w.done = false;
            w.replans++;
            walkReplans++;
          }
        }
        if (w.stuck) {
          const Player& p = players.at(id);
          std::printf(
              "walk to %s: STUCK, %s stopped at (%.0f, %.0f) after "
              "%.0f m\n",
              what.c_str(), nameOf(id).c_str(), p.x, p.y, w.metres);
          if (std::getenv("GAMBIT_WALK_DEBUG")) {
            const Path::Point& n = w.pts[std::min(w.next, w.pts.size() - 1)];
            std::printf(
                "  next waypoint (%.0f, %.0f) %zu/%zu, valid here %d, "
                "valid there %d\n",
                n.x, n.y, w.next, w.pts.size(),
                solid->isPositionValid(p.x, p.y, 16.0f),
                solid->isPositionValid(n.x, n.y, 16.0f));
            int bad = 0;
            for (int i = 0; i <= 40; i++) {
              const float x = p.x + (n.x - p.x) * i / 40.0f;
              const float y = p.y + (n.y - p.y) * i / 40.0f;
              if (!solid->isPositionValid(x, y, Config::Player::RADIUS)) bad++;
            }
            std::printf(
                "  line blocked at %d/41 samples; hero v (%.0f, %.0f) "
                "cast %d forced %.0f speed %.0f\n",
                bad, p.vx, p.vy, p.castSlot, p.forcedMs, p.speedMult);
            for (const auto& [eid, e] : enemies.getEnemies()) {
              if (e.state == EnemyState::Dead) continue;
              const float d = std::hypot(e.x - p.x, e.y - p.y);
              if (d < 200.0f)
                std::printf("  enemy %s %.0f px away, radius %.0f, camp %d\n",
                            Arena::instanceMobDef(e.mob).key, d, e.radius,
                            e.campGuard);
            }
            for (const auto& [pid, q] : players) {
              if (pid == id || q.characterId == 0) continue;
              const float d = std::hypot(q.x - p.x, q.y - p.y);
              if (d < 120.0f)
                std::printf("  hero %s %.0f px away\n", nameOf(pid).c_str(), d);
            }
          }
          walkFailures++;
          sim.walks.clear();
          return false;
        }
        all = all && w.done;
      }
      if (all) break;
      for (const auto& [id, e] : enemies.getEnemies()) {
        if (e.mob != Arena::InstanceMob::None &&
            e.mob != Arena::InstanceMob::Pylon && e.state != EnemyState::Dead &&
            !e.campGuard && e.targetPlayerId != 0) {
          // On a hero: the fight has come to the crew. (A mob out of its
          // camp walking home is not a fight.)
          engaged = true;
          if (std::getenv("GAMBIT_WALK_DEBUG") && t == 0) {
            const Player* q = players.count(e.targetPlayerId)
                                  ? &players.at(e.targetPlayerId)
                                  : nullptr;
            std::printf(
                "  engaged by %s pull %d pack %d at (%.0f, %.0f), "
                "%.0f px from its hero, home (%.0f, %.0f)\n",
                Arena::instanceMobDef(e.mob).key, e.pull, e.pack, e.x, e.y,
                q ? std::hypot(q->x - e.x, q->y - e.y) : -1.0f, e.homeX,
                e.homeY);
          }
        }
      }
      if (engaged) break;
    }
    float metres = 0.0f;
    for (auto& [id, w] : sim.walks) metres = std::max(metres, w.metres);
    walkedMetres += metres;
    walkedSeconds += t / 60.0f;
    sim.walks.clear();
    if (t >= 60 * 240) {
      std::printf("walk to %s: TIMED OUT after %.0f m\n", what.c_str(), metres);
      walkFailures++;
      return false;
    }
    if (!opts.quiet) {
      std::printf("walk to %s: %.0f m in %.0f s%s\n", what.c_str(), metres,
                  t / 60.0f, engaged ? " (a pack came to the crew)" : "");
    }
    return true;
  };

  // Run-level tallies for the summary: time from a pull's start to each
  // mob's death (by kind), and how much of the fighting time nothing was
  // near any living hero ("dead time", Pillar 1).
  std::map<std::string, std::vector<float>> killSeconds;
  long fightTicksAll = 0, deadTicksAll = 0;
  int wipeStep = 0, stepsPlayed = 0;
  bool runOver = false;
  for (size_t si = 0; si < steps.size() && !runOver; si++) {
    const int pull = static_cast<int>(si) + 1;
    const int mapPull = steps[si].mapPull;
    const bool bossStep = steps[si].boss;
    for (int attempt = 1; attempt <= 2; attempt++) {
      // This pull's mobs, and where they stand.
      std::set<uint32_t> mine;
      float cx = 0, cy = 0;
      for (auto& [id, e] : enemies.getEnemies()) {
        if (e.pull != mapPull || e.isBoss() != bossStep ||
            e.state == EnemyState::Dead)
          continue;
        mine.insert(id);
        cx += e.x;
        cy += e.y;
      }
      if (mine.empty()) break;
      cx /= mine.size();
      cy /= mine.size();
      // The pull's first pack (lowest index): the crew starts there.
      int firstPack = 1 << 30;
      for (uint32_t id : mine)
        firstPack = std::min(firstPack, enemies.find(id)->pack);
      {
        float fx = 0, fy = 0;
        int n = 0;
        for (uint32_t id : mine) {
          const Enemy* e = enemies.find(id);
          if (e->pack != firstPack) continue;
          fx += e->x;
          fy += e->y;
          n++;
        }
        cx = fx / n;
        cy = fy / n;
      }
      // --walk: 12 m short of it along the walk from where the crew stands.
      float walkX = cx, walkY = cy;
      if (opts.walk) {
        const Player* lead = nullptr;
        for (auto& [id, p] : players) {
          if (p.characterId != 0 && p.isAlive() && !lead) lead = &p;
        }
        if (lead) {
          const WalkBlocker blocker(solid, WALK_CLEARANCE);
          const Path::BlockedFn blocked = [&blocker](float x, float y) {
            return blocker(x, y);
          };
          std::vector<Path::Point> pts =
              Path::find(lead->x, lead->y, cx, cy, blocked, 40.0f, 600000);
          pts.insert(pts.begin(), Path::Point{lead->x, lead->y});
          // Back from the end by 12 m.
          float left = 12.0f * 55.0f;
          size_t k = pts.size() - 1;
          walkX = pts[k].x;
          walkY = pts[k].y;
          while (k > 0 && left > 0.0f) {
            const float seg =
                std::hypot(pts[k].x - pts[k - 1].x, pts[k].y - pts[k - 1].y);
            if (seg >= left) {
              const float f = left / std::max(1.0f, seg);
              walkX = pts[k].x + (pts[k - 1].x - pts[k].x) * f;
              walkY = pts[k].y + (pts[k - 1].y - pts[k].y) * f;
              left = 0.0f;
            } else {
              left -= seg;
              k--;
              walkX = pts[k].x;
              walkY = pts[k].y;
            }
          }
        }
      }
      // Set down 12 m short of it, on the side toward the ship.
      float dx = shipX - cx, dy = shipY - cy;
      float d = std::max(1.0f, std::hypot(dx, dy));
      dx /= d;
      dy /= d;
      float stand = 12.0f * 55.0f;
      float sx = cx + dx * stand, sy = cy + dy * stand;
      while (stand > 200.0f && solid &&
             !solid->isPositionValid(sx, sy, 40.0f)) {
        stand -= 40.0f;
        sx = cx + dx * stand;
        sy = cy + dy * stand;
      }
      int slot = 0;
      for (auto& [id, p] : players) {
        if (p.characterId == 0) continue;
        // Permadeath: the dead stay dead, where they fell, for the run.
        if (p.isDead()) continue;
        abilities.effects().clearEntity(id, false);
        p.health = p.maxHealth;
        p.deathTime = 0.0f;
        p.reviveProgress = 0.0f;
        p.healAbsorb = 0.0f;
        // A cast from the last fight does not carry into this one. Stopped
        // as the game stops one, so the kit hears of it: Zephyr's Rising
        // Gale stays locked on its target until then, and a lock left on a
        // dead mob kept him from ever casting it again.
        abilities.cancelCastForced(p);
        p.resource =
            p.characterId == Arena::CharacterId::Volgore ? 0.0f : p.resource;
        std::fill(std::begin(p.cooldownMs), std::end(p.cooldownMs), 0.0f);
        if (!opts.walk) {
          p.x = sx + (slot % 2) * 60.0f - 30.0f;
          p.y = sy + (slot / 2) * 60.0f - 30.0f;
          // The square is set down by its middle; a corner of it can be in
          // a wall, and a hero set down there never moves again. Put that
          // one on the nearest clear spot around the middle instead.
          auto clear = [&](float x, float y) {
            return !solid ||
                   solid->isPositionValid(x, y, Config::Player::RADIUS + 4.0f);
          };
          if (!clear(p.x, p.y)) {
            bool found = false;
            for (float ring = 0.0f; ring <= 240.0f && !found; ring += 30.0f) {
              for (int k = 0; k < 16 && !found; k++) {
                const float a = 6.2831853f * (k + 4 * slot) / 16;
                const float x = sx + std::cos(a) * ring,
                            y = sy + std::sin(a) * ring;
                if (clear(x, y)) {
                  p.x = x;
                  p.y = y;
                  found = true;
                }
              }
            }
            assert(found && "no clear spot within 240 of the set-down point");
          }
          p.vx = p.vy = 0.0f;
          p.forcedMs = 100.0f;
        }
        p.scrapCarried = 0;
        slot++;
      }
      if (opts.walk &&
          !walkCrewTo(walkX, walkY, "pull " + std::to_string(pull))) {
        runOver = true;
        break;
      }
      // The tank tags every pack of the pull (the planned chain).
      uint32_t tankId = 0;
      for (auto& [id, p] : players) {
        if (p.characterId != 0 && archetypeOf(id, Arena::Archetype::Defender))
          tankId = id;
      }
      {
        std::set<int> tagged;
        for (uint32_t id : mine) {
          Enemy* e = enemies.find(id);
          if (!e || e->mob == Arena::InstanceMob::Pylon ||
              tagged.count(e->pack))
            continue;
          tagged.insert(e->pack);
          if (tankId) enemies.damageEnemy(id, 0.0f, tankId);
        }
      }
      // Tallies.
      std::map<uint32_t, Enemy> before;
      for (auto& [id, e] : enemies.getEnemies()) before[id] = e;
      // Volleys from the system's running totals: a dead Hexer's own
      // counters leave with its corpse.
      const int volleysStarted0 = enemies.packStats().volleysStarted;
      const int volleysKicked0 = enemies.packStats().volleysInterrupted;
      const int volleysLanded0 = enemies.packStats().volleysLanded;
      PullReport r;
      r.pull = pull;
      r.attempt = attempt;
      metrics.startPull(pull);
      r.mobs = static_cast<int>(mine.size());
      std::map<uint32_t, std::array<float, Arena::SLOT_COUNT>> lastCd, cdLen;
      std::map<uint32_t, std::array<int, Arena::SLOT_COUNT>> castsBefore;
      std::map<uint32_t, bool> down;
      // Permadeath: who is already dead does not die again in this pull.
      for (auto& [id, p] : players) down[id] = p.characterId != 0 && p.isDead();
      std::deque<float> window;  // crew damage taken, per tick, last 2 s
      std::map<uint32_t, float> lastHealth;
      for (auto& [id, p] : players) {
        lastCd[id].fill(0.0f);
        cdLen[id].fill(0.0f);
        castsBefore[id].fill(0);
        lastHealth[id] = p.health;
      }
      // Loops (docs/design/INSTANCE_0.md, "Measuring loops"). Rotation
      // heroes (Mina, Zephyr) complete a loop at their payoff; priority
      // heroes (Volgore, Isaac) at a full pass of their priority list. The
      // first loop of a pull is the opener and is not counted.
      struct LoopTrack {
        bool armed = false, bigArmed = false;
        int loops = 0, big = 0, before = 0, bigBefore = 0;
        uint32_t pressed = 0;  // priority: slots used since the last pass
        uint8_t lastMode = 0;
        std::array<uint32_t, Arena::SLOT_COUNT> uses{};
        int busyTicks = 0, ticks = 0;
        int fullTicks = 0, windTicks = 0, squalls = 0, gales = 0;  // Zephyr
      };
      std::map<uint32_t, LoopTrack> loopOf;
      for (auto& [id, p] : players) {
        loopOf[id].uses = abilities.slotUses[id];
        loopOf[id].lastMode = p.kitMode;
      }
      float windowSum = 0, onTank = 0, engagedTicks = 0, lostMs = 0;
      std::set<uint32_t> extra;
      std::map<uint32_t, int> killTick;  // mob -> tick it was first seen dead
      long pullDeadTicks = 0;
      const int maxTicks = 60 * 240;
      int t = 0, firstDeathTick = -1;
      // A boss step: its fight, second by second, and its tallies.
      uint32_t bossId = 0;
      for (uint32_t id : mine) {
        if (enemies.find(id)->isBoss()) bossId = id;
      }
      SimMetrics::Run::BossReport bossReport;
      Enemy::Boss bossLast;
      std::string bossPhase;
      bool bossBreached = false;
      float bossPhaseT0 = 0.0f, breachT0 = 0.0f;
      std::string bossPhaseDetail;
      std::map<uint32_t, int> poisonWas;
      std::map<uint32_t, float> corrodedAt;
      int corrodedApplied = 0, corrodedCleansed = 0, corrodedRanOut = 0;
      const float isaacCleansed0 = [&] {
        for (auto& [id, p] : players) {
          if (p.characterId == Arena::CharacterId::Isaac) {
            auto it = abilities.ledgers().find(id);
            if (it == abilities.ledgers().end()) return 0.0f;
            return isaacCleanses(it->second);
          }
        }
        return 0.0f;
      }();
      if (bossId) {
        bossReport.name = Arena::instanceMobDef(enemies.find(bossId)->mob).name;
        bossReport.pull = pull;
        bossReport.start = metrics.now();
        bossPhase = "Fight";
        bossPhaseT0 = metrics.now();
      }
      for (; t < maxTicks; t++) {
        sim.step();
        metrics.step();
        if (bossId) {
          const Enemy* b = enemies.find(bossId);
          const bool up = b && b->state != EnemyState::Dead;
          if (up) bossLast = b->boss;
          const std::string phase =
              up ? EnemySystem::bossPhaseName(b->boss.phase) : "Defeated";
          const float now = metrics.now();
          // The climb is part of Refit on the chart.
          const std::string shown = phase == "Climb" ? "Refit" : phase;
          if (shown != bossPhase) {
            bossReport.phases.push_back(
                {bossPhase, bossPhaseT0, now, bossPhaseDetail});
            bossPhase = shown;
            bossPhaseT0 = now;
            bossPhaseDetail.clear();
            if (up && shown == "Refit") {
              bossPhaseDetail = "heap " + std::to_string(b->boss.heap + 1);
            }
          }
          if (up && shown == "Refit" && b->boss.overclocked) {
            bossPhaseDetail = "heap " + std::to_string(b->boss.heap + 1) +
                              ", Overclocked (a cored heap)";
          }
          const bool breached = up && b->boss.breachedMs > 0.0f;
          if (breached && !bossBreached) breachT0 = now;
          if (!breached && bossBreached) {
            bossReport.phases.push_back(
                {"Breached", breachT0, now, "+50% damage taken"});
          }
          bossBreached = breached;
          // Corroded (Oil Slick's Poison stacks): cleansed, or ran out.
          for (auto& [id, p] : players) {
            if (p.characterId == 0) continue;
            const EffectInstance* fx =
                abilities.effects().getPlayerEffects(id).findEffect(
                    EffectType::Poison);
            const int stacks = p.isDead() || !fx ? 0 : fx->stacks;
            if (stacks >=
                poisonWas[id] + Arena::Tuning::Inst::JUG_SLICK_CORRODED) {
              corrodedAt[id] = now;
              corrodedApplied++;
            }
            auto at = corrodedAt.find(id);
            if (at != corrodedAt.end() && (stacks == 0 || p.isDead())) {
              if (!p.isDead() &&
                  now - at->second <
                      Config::Effects::POISON_DURATION / 1000.0f - 0.5f) {
                corrodedCleansed++;
              } else {
                corrodedRanOut++;
              }
              corrodedAt.erase(at);
            }
            poisonWas[id] = stacks;
          }
          if (t % 60 == 0 && up) {
            SimMetrics::Run::BossReport::Sample s;
            s.t = now;
            s.health = b->health / b->maxHealth;
            s.shield = b->boss.shield / b->maxHealth;
            s.energy = b->boss.energy;
            s.phase = shown;
            s.breached = breached;
            s.overclocked = b->boss.overclocked;
            bossReport.trail.push_back(s);
          }
        }
        // Loops.
        for (auto& [id, p] : players) {
          if (p.characterId == 0 || p.isDead()) continue;
          LoopTrack& L = loopOf[id];
          const auto& uses = abilities.slotUses[id];
          uint32_t justPressed = 0;
          for (int s = 0; s < Arena::SLOT_COUNT; s++) {
            if (uses[s] != L.uses[s]) justPressed |= 1u << s;
          }
          L.uses = uses;
          int loopsNow = L.loops, bigNow = L.big;
          namespace CI = Arena::CharacterId;
          if (p.characterId == CI::Mina) {
            // The ball heated (5+) and spent; the Big One the same.
            const int heat = Arena::Tuning::minaHeat(p.resource);
            const int big = Arena::Tuning::minaBigHeat(p.resource);
            if (heat >= 5) L.armed = true;
            if (L.armed && heat == 0) {
              L.armed = false;
              L.loops++;
            }
            if (big >= 5) L.bigArmed = true;
            if (L.bigArmed && big == 0) {
              L.bigArmed = false;
              L.big++;
            }
          } else if (p.characterId == CI::Zephyr) {
            // His cycle: a burn is a Storm Cell (45 s); a big burn has the
            // Hurricane (90 s) with it. Between, he should sit at 4 Static
            // with the crew's Tailwind up.
            if (justPressed & (1u << 11)) L.loops++;
            if (justPressed & (1u << 8)) L.big++;
            const int stat = p.kitMode & Arena::Tuning::ZEPHYR_STATIC_MASK;
            const int wind =
                (p.kitMode & Arena::Tuning::ZEPHYR_TAILWIND_MASK) >>
                Arena::Tuning::ZEPHYR_TAILWIND_SHIFT;
            if (stat >= Arena::Tuning::ZEPHYR_STATIC_MAX) L.fullTicks++;
            if (wind > 0) L.windTicks++;
            if (justPressed & (1u << 3)) L.squalls++;
            if (justPressed & (1u << 1)) L.gales++;
          } else {
            // Priority: every button on the list pressed since the last pass.
            uint32_t need = 0;
            if (p.characterId == CI::Volgore) {
              need = (1u << 1) | (1u << 2) | (1u << 3) |
                     (1u << 10);  // Blood Price, Sweep, Cleave, Gore
            } else if (p.characterId == CI::Isaac) {
              // Benediction, Mending, Hallowing. Kindle belongs on the list
              // but the bots almost never press it (3 in a run): measured
              // without it until the pilot learns it.
              need = (1u << 1) | (1u << 2) | (1u << 3);
              if (justPressed & ((1u << 0) | (1u << 5)))
                justPressed |= 1u << 0;  // Palm or Ray
              need |= 1u << 0;
            }
            if (need) {
              L.pressed |= justPressed & need;
              if ((L.pressed & need) == need) {
                L.pressed = 0;
                L.loops++;
              }
            }
          }
          L.lastMode = p.kitMode;
          if (firstDeathTick < 0) {
            L.before += L.loops - loopsNow;
            L.bigBefore += L.big - bigNow;
          }
          L.ticks++;
          if (p.gcdMs > 0.0f || p.castSlot >= 0) L.busyTicks++;
        }
        // Casts: a cooldown that jumps up is a cast.
        for (auto& [id, p] : players) {
          if (p.characterId == 0) continue;
          for (int s = 0; s < Arena::SLOT_COUNT; s++) {
            if (p.cooldownMs[s] > lastCd[id][s] + 50.0f) {
              cdLen[id][s] = std::max(cdLen[id][s], p.cooldownMs[s]);
              if (firstDeathTick < 0) castsBefore[id][s]++;
            }
            lastCd[id][s] = p.cooldownMs[s];
          }
          float lost = std::max(0.0f, lastHealth[id] - p.health);
          if (p.isDead()) lost = 0.0f;
          windowSum += lost;
          lastHealth[id] = p.health;
          if (!p.isDead()) down[id] = false;  // a battle rez stood them up
          if (p.isDead() && !down[id]) {
            down[id] = true;
            metrics.death(id);
            r.heroDeaths++;
            if (r.firstHeroDown < 0) r.firstHeroDown = t / 60.0f;
          }
        }
        if (!opts.snapshot.empty() && (t == 300 || t == 1800)) {
          writeSnapshot(sim,
                        opts.snapshot + "/instance_pull" +
                            std::to_string(pull) + "_" +
                            std::to_string(t / 60) + "s.svg",
                        "instance pull " + std::to_string(pull) + ", " +
                            std::to_string(t / 60) + " s");
        }
        if (std::getenv("GAMBIT_SIM_ZEPHYR") &&
            (t % 30 == 0 || (t > 255 && t < 340))) {
          for (auto& [id, p] : players) {
            if (p.characterId != Arena::CharacterId::Zephyr) continue;
            std::printf(
                "    zephyr t=%.1fs static %d wind %d mana %d cell %.0f calm "
                "%.0f hurr %.0f gcd %.0f cast %d mode %02x uses F%u R%u E%u "
                "Q%u btn %02x\n",
                t / 60.0f, p.kitMode & 7, (p.kitMode >> 3) & 7, p.resource,
                p.cooldownMs[11], p.cooldownMs[12], p.cooldownMs[8], p.gcdMs,
                p.castSlot, p.kitMode, abilities.slotUses[id][11],
                abilities.slotUses[id][8], abilities.slotUses[id][3],
                abilities.slotUses[id][1], p.buttons);
          }
        }
        if (std::getenv("GAMBIT_SIM_KICK")) {
          static std::map<uint32_t, bool> wasCasting;
          for (auto& [eid, e] : enemies.getEnemies()) {
            const bool c =
                e.channeling && e.hardCast && e.state != EnemyState::Dead;
            if (c && !wasCasting[eid]) {
              for (auto& [pid, p] : players) {
                if (p.characterId != Arena::CharacterId::Zephyr) continue;
                std::printf(
                    "    volley t=%.1fs hexer %u poise %.0f/%.0f: zephyr %.0f "
                    "px, kick cd %.0f, casting %d, dead %d, stunned? mana %d\n",
                    t / 60.0f, eid, e.poise, e.poiseMax(),
                    std::hypot(p.x - e.x, p.y - e.y), p.cooldownMs[5],
                    p.castSlot, (int)p.isDead(), p.resource);
              }
            }
            wasCasting[eid] = c;
          }
        }
        // GAMBIT_SIM_ATROPHY: the Overlord's chain and Zephyr's answers, ten
        // times a second from 10 s before it is due until it ends.
        if (std::getenv("GAMBIT_SIM_ATROPHY") && t % 6 == 0) {
          for (auto& [eid, e] : enemies.getEnemies()) {
            if (e.mob != Arena::InstanceMob::BroodOverlord ||
                e.state == EnemyState::Dead)
              continue;
            const auto& b = e.boss;
            if (b.atrophyLeft == 0 && b.atrophyMs > 10000.0f) continue;
            for (auto& [pid, p] : players) {
              if (p.characterId != Arena::CharacterId::Zephyr) continue;
              std::printf(
                  "    atrophy t=%.1fs due %.1f left %d cast %d wind %.0f "
                  "kicked %d/%d poise %.0f cell %.0f by %u | zephyr %.0f px "
                  "static %d mana %d cast %d cd kick %.1f drop %.1f clap %.1f "
                  "cell %.1f calm %.1f hurr %.1f gcd %.1f\n",
                  t / 60.0f, b.atrophyMs / 1000.0f, b.atrophyLeft,
                  (int)b.atrophyCasting, e.windupMs, b.atrophyKicked,
                  b.atrophyCasts, e.poise, e.stormStored, e.stormCellBy,
                  std::hypot(p.x - e.x, p.y - e.y), p.kitMode & 7, p.resource,
                  p.castSlot, p.cooldownMs[5] / 1000.0f,
                  p.cooldownMs[6] / 1000.0f, p.cooldownMs[7] / 1000.0f,
                  p.cooldownMs[11] / 1000.0f, p.cooldownMs[12] / 1000.0f,
                  p.cooldownMs[8] / 1000.0f, p.gcdMs / 1000.0f);
              if (std::getenv("GAMBIT_SIM_ATROPHY")[0] == '2')
                std::printf(
                    "      lock %d tgt %u aim (%.0f,%.0f) boss (%.0f,%.0f) r "
                    "%.0f lockMs %.0f silenced %d btn %02x\n",
                    p.kitCounter[3], p.attackTargetId, p.aimX, p.aimY, e.x, e.y,
                    e.radius, p.actionLockMs,
                    (int)!abilities.effects()
                        .calculateModifiers(pid, false)
                        .canUseAbilities,
                    p.buttons);
            }
          }
        }
        // GAMBIT_SIM_CREW=<pull>: where the crew is, every 2 s of that pull
        // (GAMBIT_SIM_CREW_EVERY=<frames> for a finer look, e.g. 6).
        static const int crewEvery = [] {
          const char* v = std::getenv("GAMBIT_SIM_CREW_EVERY");
          return v && std::atoi(v) > 0 ? std::atoi(v) : 120;
        }();
        if (const char* crewPull = std::getenv("GAMBIT_SIM_CREW");
            crewPull && std::atoi(crewPull) == pull && t % crewEvery == 0) {
          std::printf(
              "    t=%.1fs %s", t / 60.0f,
              sim.crewBrain() ? Crew::modeName(sim.crewBrain()->mode()) : "");
          for (auto& [pid, p] : players) {
            if (p.characterId == 0) continue;
            const Enemy* tgt = enemies.find(p.attackTargetId);
            std::printf("  %s (%.0f,%.0f) %.0f%%%s tgt %s", nameOf(pid).c_str(),
                        p.x, p.y, 100.0f * p.health / p.maxHealth,
                        p.isDead() ? " DEAD" : "",
                        tgt ? Arena::instanceMobDef(tgt->mob).key : "-");
            if (p.castSlot >= 0) {
              std::printf(" cast %d %.0f/%.0f", p.castSlot, p.castMs,
                          p.castTotalMs);
            }
            if (sim.crewBrain()) {
              auto tr = sim.crewBrain()->traces().find(pid);
              if (tr != sim.crewBrain()->traces().end()) {
                std::printf(" [%s]", tr->second.why);
              }
            }
          }
          for (const auto& [eid, e] : enemies.getEnemies()) {
            for (const Enemy::Boss::Tell& tl : e.boss.tells) {
              if (!tl.shape.active) continue;
              std::printf(
                  "  | tell %d in %.0f ms dir (%.2f,%.2f) from (%.0f,%.0f)",
                  tl.kind, tl.windupMs, tl.shape.dirX, tl.shape.dirY,
                  tl.shape.x, tl.shape.y);
            }
          }
          std::printf("\n");
        }
        if (std::getenv("GAMBIT_SIM_HEXER") && t % 60 == 0) {
          for (uint32_t id : mine) {
            Enemy* e = enemies.find(id);
            if (!e || e->state == EnemyState::Dead ||
                e->mob != Arena::InstanceMob::Hexer)
              continue;
            float near = 1e9f;
            bool sight = false;
            for (auto& [pid, p] : players) {
              if (p.characterId == 0 || p.isDead()) continue;
              const float d = std::hypot(p.x - e->x, p.y - e->y);
              near = std::min(near, d);
              if (d < 700.0f && enemies.lineOfSight(e->x, e->y, p.x, p.y))
                sight = true;
            }
            std::printf(
                "    hexer %u t=%ds camp %d state %d cd %.0f intr %.0f chan %d "
                "near %.0f sight %d role %d\n",
                id, t / 60, e->campGuard, (int)e->state, e->channelCdMs,
                e->interruptedMs, (int)e->channeling, near, (int)sight,
                (int)e->packRole);
          }
        }
        if (std::getenv("GAMBIT_SIM_DEBUG") &&
            (t == 5 || t == 120 || t == 1200 || t == 60 * 240 - 1)) {
          for (uint32_t id : mine) {
            Enemy* e = enemies.find(id);
            if (!e || e->state == EnemyState::Dead) continue;
            float near = 1e9f;
            for (auto& [pid, p] : players) {
              if (p.characterId != 0 && !p.isDead())
                near = std::min(near, std::hypot(p.x - e->x, p.y - e->y));
            }
            std::printf(
                "    t=%ds mob %d pack %d camp %d state %d target %u hp "
                "%.0f/%.0f nearest hero %.0f home %.0f\n",
                t / 60, static_cast<int>(e->mob), e->pack, e->campGuard,
                static_cast<int>(e->state), e->targetPlayerId, e->health,
                e->maxHealth, near,
                std::hypot(e->x - e->homeX, e->y - e->homeY));
          }
        }
        window.push_back(windowSum);
        if (window.size() > 120) {
          r.spike2s = std::max(r.spike2s, window.back() - window.front());
          window.pop_front();
        }
        int alive = 0;
        for (uint32_t id : mine) {
          Enemy* e = enemies.find(id);
          if (!e || e->state == EnemyState::Dead) {
            if (firstDeathTick < 0) firstDeathTick = t;
            if (!killTick.count(id)) killTick[id] = t;
            continue;
          }
          alive++;
          if (e->targetPlayerId != 0) {
            engagedTicks += 1;
            if (archetypeOf(e->targetPlayerId, Arena::Archetype::Defender))
              onTank += 1;
          }
        }
        for (auto& [id, e] : enemies.getEnemies()) {
          if (!mine.count(id) && e.mob != Arena::InstanceMob::None &&
              !e.campGuard && e.state != EnemyState::Dead) {
            extra.insert(id);
          }
        }
        // Dead time: no live enemy of this pull within half a screen of
        // any living hero.
        {
          bool near = false;
          for (uint32_t id : mine) {
            Enemy* e = enemies.find(id);
            if (!e || e->state == EnemyState::Dead) continue;
            for (auto& [pid, p] : players) {
              if (p.characterId == 0 || p.isDead()) continue;
              if (std::hypot(p.x - e->x, p.y - e->y) <= DEAD_TIME_RANGE) {
                near = true;
                break;
              }
            }
            if (near) break;
          }
          if (!near && alive > 0) pullDeadTicks++;
        }
        if (alive == 0) {
          r.cleared = true;
          break;
        }
        // The crew lost the fight (the brain wandered off, or a mob is
        // stuck behind a wall): after 2 s with nothing of the pull near,
        // set the crew down beside the nearest survivor. Walks are accepted
        // for now; the report counts these.
        {
          // Pylons count only once nothing else is up (bots ignore a
          // planted totem until then, and must then be set on it).
          bool fighters = false;
          for (uint32_t id : mine) {
            Enemy* e = enemies.find(id);
            if (e && e->state != EnemyState::Dead &&
                e->mob != Arena::InstanceMob::Pylon)
              fighters = true;
          }
          Enemy* nearestMob = nullptr;
          float best = 1e9f;
          for (uint32_t id : mine) {
            Enemy* e = enemies.find(id);
            if (!e || e->state == EnemyState::Dead) continue;
            if (fighters && e->mob == Arena::InstanceMob::Pylon) continue;
            for (auto& [pid, p] : players) {
              if (p.characterId == 0 || p.isDead()) continue;
              const float d = std::hypot(p.x - e->x, p.y - e->y);
              if (d < best) {
                best = d;
                nearestMob = e;
              }
            }
          }
          const float lostAt = fighters ? 1000.0f : 260.0f;
          lostMs =
              (nearestMob && best > lostAt) ? lostMs + 1000.0f / 60.0f : 0.0f;
          if (nearestMob && lostMs > 2000.0f) {
            lostMs = 0.0f;
            r.regroups++;
            int k = 0;
            // --walk: the crew walks back to the fight (no set-down).
            std::unique_ptr<WalkBlocker> blocker;
            Path::BlockedFn blocked;
            if (opts.walk) {
              blocker = std::make_unique<WalkBlocker>(solid, WALK_CLEARANCE);
              blocked = [&blocker](float x, float y) {
                return (*blocker)(x, y);
              };
              sim.walks.clear();
            }
            for (auto& [id, p] : players) {
              if (p.characterId == 0 || p.isDead()) continue;
              float px = nearestMob->x + std::cos(k * 1.57f) * 220.0f;
              float py = nearestMob->y + std::sin(k * 1.57f) * 220.0f;
              if (solid && !solid->isPositionValid(px, py, 20.0f)) {
                px = nearestMob->x;
                py = nearestMob->y;
              }
              k++;
              if (opts.walk) {
                Simulation::Walk w;
                w.pts = Path::find(p.x, p.y, px, py, blocked, 40.0f, 600000);
                w.goalX = px;
                w.goalY = py;
                w.lastX = p.x;
                w.lastY = p.y;
                sim.walks[id] = std::move(w);
                continue;
              }
              p.x = px;
              p.y = py;
              p.forcedMs = 100.0f;
            }
          }
        }
        bool anyUp = false;
        for (auto& [id, p] : players) {
          if (p.characterId != 0 && !p.isDead()) anyUp = true;
        }
        if (!anyUp) {
          r.wiped = true;
          break;
        }
      }
      sim.walks.clear();  // --walk: a regroup walk ends with the fight
      if (std::getenv("GAMBIT_WALK_DEBUG") && !r.cleared && !r.wiped) {
        for (uint32_t id : mine) {
          const Enemy* e = enemies.find(id);
          if (!e || e->state == EnemyState::Dead) continue;
          std::printf(
              "  left standing: %s at (%.0f, %.0f) home (%.0f, %.0f), "
              "valid %d, camp %d, health %.0f\n",
              Arena::instanceMobDef(e->mob).key, e->x, e->y, e->homeX, e->homeY,
              solid->isPositionValid(e->x, e->y, 16.0f), e->campGuard,
              e->health);
        }
      }
      r.seconds = t / 60.0f;
      stepsPlayed++;
      fightTicksAll += t;
      deadTicksAll += pullDeadTicks;
      for (const auto& [id, kt] : killTick) {
        auto b = before.find(id);
        if (b == before.end()) continue;
        if (b->second.mob == Arena::InstanceMob::None) continue;
        killSeconds[Arena::instanceMobDef(b->second.mob).key].push_back(kt /
                                                                        60.0f);
      }
      if (r.wiped) wipeStep = pull;
      r.firstDeath = firstDeathTick < 0 ? -1.0f : firstDeathTick / 60.0f;
      r.extra = static_cast<int>(extra.size());
      if (std::getenv("GAMBIT_WALK_DEBUG")) {
        for (uint32_t id : extra) {
          Enemy* e = enemies.find(id);
          if (!e) continue;
          std::printf("  chained: %s home (%.0f, %.0f)%s\n",
                      Arena::instanceMobDef(e->mob).key, e->homeX, e->homeY,
                      e->state == EnemyState::Dead ? " dead" : "");
        }
      }
      r.tankShare = engagedTicks > 0 ? onTank / engagedTicks : 0;
      r.castsStarted = enemies.packStats().volleysStarted - volleysStarted0;
      r.castsKicked = enemies.packStats().volleysInterrupted - volleysKicked0;
      r.castsLanded = enemies.packStats().volleysLanded - volleysLanded0;
      for (auto& [id, e] : enemies.getEnemies()) {
        auto b = before.find(id);
        if (b != before.end())
          r.specials += e.specialsLanded - b->second.specialsLanded;
      }
      // The crew's damage: health every instance mob lost (the dead count
      // whole; corpses may already be gone).
      for (auto& [id, b] : before) {
        if (b.mob == Arena::InstanceMob::None || b.state == EnemyState::Dead)
          continue;
        Enemy* e = enemies.find(id);
        r.dealt +=
            b.health - ((e && e->state != EnemyState::Dead) ? e->health : 0.0f);
      }
      // Loops before the first kill, the opener (the first loop) left out.
      std::vector<float> all;
      for (auto& [id, p] : players) {
        if (p.characterId == 0) continue;
        const LoopTrack& L = loopOf[id];
        const float after = static_cast<float>(std::max(0, L.before - 1));
        all.push_back(after);
        HeroLoops& h = loopsByHero[nameOf(id)];
        h.after.push_back(after);
        h.opened += L.before > 0;
        h.big += L.bigBefore;
        h.busy += L.ticks ? static_cast<float>(L.busyTicks) / L.ticks : 0.0f;
        h.pulls++;
        h.full += L.ticks ? static_cast<float>(L.fullTicks) / L.ticks : 0.0f;
        h.wind += L.ticks ? static_cast<float>(L.windTicks) / L.ticks : 0.0f;
        h.squalls += L.squalls;
        h.gales += L.gales;
        h.burns += L.loops;
        h.priority = p.characterId == Arena::CharacterId::Volgore ||
                     p.characterId == Arena::CharacterId::Isaac;
      }
      std::sort(all.begin(), all.end());
      r.cyclesMedian = all.empty() ? 0.0f : all[all.size() / 2];
      reports.push_back(r);
      if (bossId) {
        const float now = metrics.now();
        if (bossPhase != "Defeated") {
          bossReport.phases.push_back(
              {bossPhase, bossPhaseT0, now, bossPhaseDetail});
        }
        if (bossBreached) {
          bossReport.phases.push_back(
              {"Breached", breachT0, now, "+50% damage taken"});
        }
        bossReport.result =
            r.cleared ? "killed" : (r.wiped ? "wiped" : "timeout");
        bossReport.seconds = r.seconds;
        const Enemy::Boss& B = bossLast;
        // Deaths in this fight, by the mechanic that hit them hardest.
        std::map<std::string, int> killedBy;
        int fightDeaths = 0;
        for (const auto& d : metrics.deathNotes()) {
          if (d.pull != pull) continue;
          fightDeaths++;
          std::string top =
              d.sources.empty() ? d.biggestFrom : d.sources.front().first;
          const size_t colon = top.find(": ");
          killedBy[colon == std::string::npos ? top : top.substr(colon + 2)]++;
        }
        auto kills = [&](const char* m) {
          auto it = killedBy.find(m);
          return it == killedBy.end() ? 0 : it->second;
        };
        float cleansed = -isaacCleansed0;
        for (auto& [id, p] : players) {
          if (p.characterId != Arena::CharacterId::Isaac) continue;
          auto it = abilities.ledgers().find(id);
          if (it == abilities.ledgers().end()) continue;
          cleansed += isaacCleanses(it->second);
        }
        using M = SimMetrics::Run::BossReport::Mechanic;
        auto dead = [&](const char* m) {
          return std::to_string(kills(m)) + " deaths led by it";
        };
        const bool overlord = bossReport.name == std::string("Brood Overlord");
        const bool fiend = bossReport.name == std::string("The Altar Fiend");
        if (fiend) {
          bossReport.mechanics = {
              M{"Altar Rite", "block every beam", B.beams, B.beamsSoaked,
                B.beams - B.beamsSoaked,
                std::to_string(B.rites) + " rites; " + dead("Altar Rite")},
              M{"Hellbrand", "clear it in a Flaying Sweep", B.brandsDealt,
                B.brandsDealt - B.bursts, B.bursts,
                std::to_string(B.stacksCleared) + " stacks cleared, " +
                    std::to_string(B.burstStacks) + " burst; " +
                    dead("Hellbrand")},
              M{"Flaying Sweep", "branded heroes step in", B.sweeps,
                B.sweepHits, 0, dead("Flaying Sweep")},
              M{"Chop Down", "tank defensive; clear stacks first", B.chops,
                B.chops - kills("Chop Down"), kills("Chop Down"),
                std::to_string(B.puddles) + " puddles; " + dead("Chop Down")},
              M{"Cleavers", "dodge the blades", B.cleaverTicks, 0,
                B.cleaverTicks, dead("Whirling Cleavers")},
          };
        } else if (overlord) {
          bossReport.mechanics = {
              M{"Brood Venom", "the healer's steady load", B.venomTicks,
                B.venomTicks, 0, dead("Brood Venom")},
              M{"Toxic Atrophy", "kick every cast", B.atrophyCasts,
                B.atrophyKicked, B.atrophyCasts - B.atrophyKicked,
                dead("Toxic Atrophy")},
              M{"Lunge", "step out of the line", B.lunges,
                B.lunges - B.lungeHits, B.lungeHits, dead("Vindictive Lunge")},
              M{"Venom Jet", "step out of the frontal", B.jets,
                B.jets - B.jetHits, B.jetHits, dead("Venom Jet")},
              M{"Death Coil", "get away from it (or dash)", B.tethersMade,
                B.tethersSnapped, B.tethersMade - B.tethersSnapped,
                std::to_string(static_cast<int>(B.tetherDamage)) +
                    " tether damage; " + dead("Death Coil")},
              M{"Coil Spawn", "kill them (mirrored onto it)", B.spawnsMade,
                B.spawnsKilled, B.spawnsMade - B.spawnsKilled,
                std::to_string(static_cast<int>(B.mirrored)) +
                    " damage mirrored"},
              M{"Recoil", "dodge the lines", B.recoilLines,
                B.recoilLines - B.recoilHits, B.recoilHits, dead("Recoil")},
          };
        } else
          bossReport.mechanics = {
              M{"Piston Stomp", "be topped up (healer)", B.stomps,
                B.stomps - kills("Piston Stomp"), kills("Piston Stomp"),
                dead("Piston Stomp")},
              M{"Salvage / Refit", "tank drags it to the dull heap", B.refits,
                B.refits - B.overclocks, B.overclocks,
                std::to_string(B.overclocks) +
                    " Refits on a cored heap (Overclocked)"},
              M{"Overload Cells", "everyone soaks one", B.cellsMade,
                B.cellsSoaked, B.cellsMade - B.cellsSoaked,
                dead("Overload Cell")},
              M{"Breached", "break the shield, then burst", B.refits,
                B.shieldsBroken, B.refits - B.shieldsBroken,
                std::to_string(static_cast<int>(B.shieldDamage)) +
                    " damage into shields"},
              M{"Rivet Spray", "spread loosely", B.sprayCones,
                B.sprayCones - B.sprayExtra, B.sprayExtra,
                std::to_string(B.sprayHits) + " hits from " +
                    std::to_string(B.sprays) + " volleys; " +
                    dead("Rivet Spray")},
              M{"Oil Slick", "step out of the line", B.slicks,
                B.slicks - B.slickHits, B.slickHits, dead("Oil Slick")},
              M{"Corroded", "dispel it (Isaac's Mending)", corrodedApplied,
                corrodedCleansed, corrodedRanOut,
                std::to_string(static_cast<int>(cleansed)) +
                    " debuff stacks of any kind cleansed by Isaac in the "
                    "fight"},
              M{"Hammer Arm", "tank defensive, healer attention", B.hammers,
                B.hammers - kills("Hammer Arm"), kills("Hammer Arm"),
                dead("Hammer Arm")},
          };
        (void)fightDeaths;
        metrics.bosses.push_back(bossReport);
        if (summary) {
          (*summary)["boss reached"] = 1.0;
          (*summary)["boss killed"] = r.cleared ? 1.0 : 0.0;
          (*summary)["boss seconds"] = r.seconds;
          (*summary)["boss deaths"] = r.heroDeaths;
          (*summary)["boss refits"] = B.refits;
          (*summary)["boss refits overclocked"] = B.overclocks;
          (*summary)["boss cells soaked %"] =
              B.cellsMade ? 100.0 * B.cellsSoaked / B.cellsMade : 0.0;
          (*summary)["boss shields broken"] = B.shieldsBroken;
          (*summary)["boss spray extra hits"] = B.sprayExtra;
          (*summary)["boss slick hits"] = B.slickHits;
          (*summary)["boss health left %"] =
              bossReport.trail.empty() || r.cleared
                  ? 0.0
                  : 100.0 * bossReport.trail.back().health;
        }
        if (!opts.quiet) {
          std::printf("boss %s: %s in %.1fs, deaths %d\n",
                      bossReport.name.c_str(), bossReport.result.c_str(),
                      r.seconds, r.heroDeaths);
          for (const auto& m : bossReport.mechanics) {
            std::printf("  %-16s casts %3d  handled %3d  missed %3d  (%s) %s\n",
                        m.name.c_str(), m.casts, m.handled, m.missed,
                        m.answer.c_str(), m.note.c_str());
          }
          for (const auto& s : bossReport.phases) {
            std::printf("  phase %-9s %6.1f - %6.1f  %s\n", s.name.c_str(),
                        s.t0 - bossReport.start, s.t1 - bossReport.start,
                        s.detail.c_str());
          }
        }
      }
      metrics.endPull(r.cleared ? "cleared" : (r.wiped ? "wiped" : "timeout"),
                      r.seconds);
      if (!r.cleared && !r.wiped && !opts.quiet) {
        for (uint32_t id : mine) {
          Enemy* e = enemies.find(id);
          if (!e || e->state == EnemyState::Dead) continue;
          float best = 1e9f;
          for (auto& [pid, p] : players)
            if (p.characterId != 0 && !p.isDead())
              best = std::min(best, std::hypot(p.x - e->x, p.y - e->y));
          std::printf(
              "  left: %s pack %d hp %.0f at (%.0f,%.0f) state %d camp %d "
              "target %u, nearest hero %.0f px\n",
              Arena::instanceMobDef(e->mob).key, e->pack, e->health, e->x, e->y,
              (int)e->state, (int)e->campGuard, e->targetPlayerId, best);
        }
      }
      if (!opts.quiet) {
        std::printf(
            "pull %d%s: %s in %.1fs, %d mobs (+%d chained), first kill "
            "%.1fs, loops before it %.0f (median), hero deaths %d, "
            "volleys %d/%d/%d, on tank %.0f%%, worst 2 s %.0f, crew dps %.0f, "
            "regroups %d\n",
            pull, attempt > 1 ? " (again)" : "",
            r.cleared ? "CLEARED" : (r.wiped ? "WIPED" : "TIMED OUT"),
            r.seconds, r.mobs, r.extra, r.firstDeath, r.cyclesMedian,
            r.heroDeaths, r.castsStarted, r.castsKicked, r.castsLanded,
            100.0f * r.tankShare, r.spike2s,
            r.dealt / std::max(1.0f, r.seconds), r.regroups);
      }
      // A wipe: permadeath, the run is over.
      if (r.wiped) {
        runOver = true;
        break;
      }
      // Permadeath: before the crew moves on, a Winger with a battle rez
      // walks back to any body it can still raise and raises it (the
      // pilot does it at high priority; up to a Rekindle cooldown and the
      // walk). Bodies stay where they fell.
      for (int w = 0; w < 75 * 60; w++) {
        bool raisable = false, rezzer = false;
        for (auto& [id, p] : players) {
          if (p.characterId == 0) continue;
          if (p.isDead() && !p.soulSpent) raisable = true;
          if (p.isAlive() && p.characterId == Arena::CharacterId::Isaac)
            rezzer = true;
        }
        if (!raisable || !rezzer) break;
        sim.step();
        metrics.step();
      }
      // Anything chained in and still up is finished before the next pull.
      break;
    }
  }
  // A wipe is seen here the tick it happens; one more lets the director
  // count it (and the last deaths) before the run is read.
  if (runOver) sim.step();
  // --walk: on into the last boss room. The run finishes there once every
  // door is open.
  bool reachedEnd = false;
  if (opts.walk && !runOver && walkFailures == 0) {
    const float fx = director.instanceRun().finishX;
    const float fy = director.instanceRun().finishY;
    if (walkCrewTo(fx, fy, "the last boss room")) {
      for (int t = 0; t < 120 && !director.instanceRun().finished; t++) {
        sim.step();
      }
      reachedEnd =
          director.instanceRun().finished && !director.instanceRun().failed;
      if (!reachedEnd) {
        std::printf(
            "walk: in the last boss room but the run did not finish "
            "(doors %d of %d open)\n",
            __builtin_popcount(director.instanceRun().doorsOpen),
            __builtin_popcount(director.instanceRun().gates));
        walkFailures++;
      }
    }
  }
  // The run as it ended (a fresh one replaces it below).
  const MatchDirector::InstanceRun run = director.instanceRun();
  // Won: the result stays up, then a fresh run starts at the entrance with
  // the map's mobs back (the Altar Fiend standing again).
  if (reachedEnd) {
    const int wait = static_cast<int>(Arena::Tuning::Inst::RUN_RESTART_MS /
                                      Config::Timing::TARGET_DELTA_MS) +
                     10;
    for (int t = 0; t < wait; t++) sim.step();
    bool fiend = false;
    for (const auto& [id, e] : sim.game().getEnemySystem()->getEnemies()) {
      if (e.mob == Arena::InstanceMob::AltarFiend &&
          e.state != EnemyState::Dead) {
        fiend = true;
      }
    }
    const bool fresh = !director.instanceRun().finished &&
                       director.instanceRun().forces == 0 && fiend;
    std::printf("walk: %s\n", fresh ? "a fresh run started after the win"
                                    : "NO fresh run after the win");
    if (!fresh) walkFailures++;
  }
  int started = 0, kicked = 0, landed = 0;
  for (const PullReport& r : reports) {
    started += r.castsStarted;
    kicked += r.castsKicked;
    landed += r.castsLanded;
  }
  // The run, as JSON (docs/design/SIM_METRICS.md).
  auto writeMetrics = [&](const std::string& path) -> bool {
    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) {
      std::fprintf(stderr, "cannot write %s\n", path.c_str());
      return false;
    }
    std::fprintf(
        f,
        "{\"crew\": \"%s\", \"seed\": %u, \"forces\": %d, "
        "\"forcesRequired\": %d, \"deaths\": %d, \"wipes\": %d,\n"
        "\"volleys\": {\"started\": %d, \"kicked\": %d, \"landed\": %d},\n"
        "\"pulls\": [",
        crew.c_str(), seed, run.forces, run.forcesRequired, run.deaths,
        run.wipes, started, kicked, landed);
    for (size_t i = 0; i < reports.size(); i++) {
      const PullReport& r = reports[i];
      std::fprintf(f,
                   "%s\n  {\"pull\": %d, \"attempt\": %d, \"result\": \"%s\", "
                   "\"seconds\": %.1f, \"mobs\": %d, \"chained\": %d, "
                   "\"firstKill\": %.1f, \"heroDeaths\": %d, \"volleys\": %d, "
                   "\"kicked\": %d, \"landed\": %d, \"onTank\": %.2f, "
                   "\"worst2s\": %.0f, \"crewDps\": %.0f, \"regroups\": %d}",
                   i ? "," : "", r.pull, r.attempt,
                   r.cleared ? "cleared" : (r.wiped ? "wiped" : "timeout"),
                   r.seconds, r.mobs, r.extra, r.firstDeath, r.heroDeaths,
                   r.castsStarted, r.castsKicked, r.castsLanded, r.tankShare,
                   r.spike2s, r.dealt / std::max(1.0f, r.seconds), r.regroups);
    }
    std::fprintf(f, "],\n");
    metrics.writeJson(f);
    std::fprintf(f, "}\n");
    std::fclose(f);
    std::printf("  metrics written to %s\n", path.c_str());
    return true;
  };
  metrics.finish();
  if (summary) {
    metrics.summarize(*summary);
    (*summary)["wipes"] = run.wipes;
    if (opts.walk) {
      (*summary)["walk reached last room"] = reachedEnd ? 1.0 : 0.0;
      (*summary)["walk dead ends or stuck"] = walkFailures;
      (*summary)["walk re-clicks"] = walkReplans;
      (*summary)["walk metres"] = walkedMetres;
      (*summary)["walk seconds"] = walkedSeconds;
    }
    // The run: a win is the last boss of the route down with no wipe.
    const bool bossDown =
        summary->count("boss killed") && (*summary)["boss killed"] > 0.5;
    (*summary)["run won"] = bossDown && run.wipes == 0 ? 1.0 : 0.0;
    int cleared = 0;
    for (const PullReport& r : reports) cleared += r.cleared ? 1 : 0;
    (*summary)["pulls cleared"] = cleared;
    (*summary)["pulls in route"] = static_cast<double>(steps.size());
    (*summary)["wipe at step"] = wipeStep;  // 0: no wipe
    for (size_t k = 1; k <= steps.size(); k++) {
      (*summary)["wiped at step " + std::to_string(k)] =
          wipeStep == static_cast<int>(k);
    }
    int rezzes = 0, deadAtEnd = 0, soulsSpent = 0;
    for (auto& [id, p] : players) {
      if (p.characterId == 0) continue;
      if (p.soulSpent) soulsSpent++;
      if (p.isDead()) deadAtEnd++;
    }
    rezzes = soulsSpent;  // a spent soul is a battle rez used on that hero
    (*summary)["battle rezzes used"] = rezzes;
    (*summary)["heroes dead at end"] = deadAtEnd;
    (*summary)["fight seconds"] = fightTicksAll / 60.0;
    (*summary)["seconds per step"] =
        stepsPlayed ? fightTicksAll / 60.0 / stepsPlayed : 0.0;
    (*summary)["dead time %"] =
        fightTicksAll ? 100.0 * deadTicksAll / fightTicksAll : 0.0;
    for (const auto& [mob, v] : killSeconds) {
      double sum = 0;
      for (float x : v) sum += x;
      (*summary)["kill s " + mob + " (from pull start)"] = sum / v.size();
    }
    // Per hero: totals over the whole run and the score the match keeps.
    // Who tops the run, by raw score and by rating (#198).
    uint32_t topRaw = 0, topRating = 0;
    for (auto& [id, p] : players) {
      if (p.characterId == 0) continue;
      const Arena::KitInfo* kit = Arena::kitInfo(p.characterId);
      if (!kit) continue;
      auto rate = [&](uint32_t pid) {
        const Player& q = players.at(pid);
        return Arena::ratingPercent(Arena::kitInfo(q.characterId)->archetype,
                                    q.score);
      };
      if (!topRaw || p.score > players.at(topRaw).score) topRaw = id;
      if (!topRating || rate(id) > rate(topRating)) topRating = id;
    }
    for (auto& [id, p] : players) {
      if (p.characterId == 0) continue;
      const std::string n = nameOf(id) + " ";
      (*summary)[n + "score"] = p.score;
      if (const Arena::KitInfo* kit = Arena::kitInfo(p.characterId)) {
        (*summary)[n + "rating"] =
            Arena::ratingPercent(kit->archetype, p.score);
        (*summary)[n + "role"] = static_cast<double>(kit->archetype);
      }
      (*summary)[n + "top raw"] = id == topRaw ? 1 : 0;
      (*summary)[n + "top rating"] = id == topRating ? 1 : 0;
      if (auto tl = abilities.tallies().find(id);
          tl != abilities.tallies().end()) {
        double cc = 0;
        for (int k = static_cast<int>(AbilitySystem::Prevent::Stun);
             k < static_cast<int>(AbilitySystem::Prevent::Count); k++) {
          cc += tl->second.prevented[k];
        }
        static const char* kinds[] = {
            "guard",   "fortified", "shield",   "intercept", "share",
            "cleanse", "taunt",     "kite",     "stun",      "root",
            "slow",    "shove",     "interrupt"};
        static_assert(sizeof(kinds) / sizeof(kinds[0]) ==
                      static_cast<size_t>(AbilitySystem::Prevent::Count));
        for (int k = 0; k < static_cast<int>(AbilitySystem::Prevent::Count);
             k++) {
          (*summary)[n + "prevented hp: " + kinds[k]] = tl->second.prevented[k];
        }
        (*summary)[n + "prevented hp: self"] = tl->second.preventedSelf;
        (*summary)[n + "prevented points capped"] = tl->second.preventedCapped;
        (*summary)[n + "prevented points"] = tl->second.preventedPoints;
        (*summary)[n + "cc hp"] = cc;
        // Points the control earned, before the window cap.
        (*summary)[n + "cc points"] = cc * 0.25 * opts.preventedShare;
        (*summary)[n + "saves"] = tl->second.saves;
      }
      auto it = abilities.ledgers().find(id);
      if (it == abilities.ledgers().end()) continue;
      double dmg = 0, heal = 0, prevented = 0;
      for (int b = 0; b < AbilitySystem::Ledger::N; b++) {
        dmg += it->second.damage[b];
        heal += it->second.heal[b];
        prevented += it->second.prevented[b];
      }
      (*summary)[n + "damage total"] = dmg;
      (*summary)[n + "healing total"] = heal;
      (*summary)[n + "damage prevented total"] = prevented;
    }
  }
  // A walk that hit a dead end or got stuck fails the run (a wipe does not).
  const int walkRc = opts.walk && walkFailures > 0 ? 4 : 0;
  if (opts.batch) {
    if (!opts.metrics.empty() && !writeMetrics(seedPath(opts.metrics, seed))) {
      return 1;
    }
    return walkRc ? walkRc : (metrics.balanced() ? 0 : 3);
  }
  std::printf("\nInstance route: crew %s (seed %u)%s\n", crew.c_str(), seed,
              opts.brain ? ", crew brain" : ", classic");
  std::printf(
      "  forces %d / %d (%.0f%%), doors open %d of %d, deaths %d, "
      "wipes %d\n",
      run.forces, run.forcesRequired,
      100.0f * run.forces / std::max(1, run.forcesRequired),
      __builtin_popcount(run.doorsOpen), __builtin_popcount(run.gates),
      run.deaths, run.wipes);
  if (opts.walk) {
    std::printf(
        "  walk: %.0f m in %.0f s, %s, %d dead ends or stuck, "
        "%d re-clicks (a stalled walk planned again)\n",
        walkedMetres, walkedSeconds,
        reachedEnd ? "reached the last boss room (run finished)"
                   : (runOver ? "the run ended before the last room"
                              : "did not reach the last boss room"),
        walkFailures, walkReplans);
  }
  std::printf("  volleys: %d started, %d kicked, %d got through\n", started,
              kicked, landed);
  std::printf(
      "  casts by slot (Primary Q W E ShQ ShW ShE R Flash D F ShR ShD ShF):\n");
  for (auto& [id, p] : players) {
    if (p.characterId == 0) continue;
    std::printf("    %-10s", nameOf(id).c_str());
    for (int s = 0; s < Arena::SLOT_COUNT; s++) {
      if (s == static_cast<int>(Arena::AbilitySlot::Core)) continue;
      std::printf(" %4u", abilities.slotUses[id][s]);
    }
    std::printf("\n");
  }
  std::printf(
      "  loops after the opener, before the first kill (target 2-3):\n");
  for (auto& [hero, h] : loopsByHero) {
    float sum = 0;
    for (float c : h.after) sum += c;
    std::printf(
        "    %-10s %-8s mean %.1f loops, opener done in %d of %d pulls, "
        "big loops %d, busy %.0f%%\n",
        hero.c_str(), h.priority ? "priority" : "rotation",
        h.after.empty() ? 0.0f : sum / h.after.size(), h.opened, h.pulls, h.big,
        100.0f * h.busy / std::max(1, h.pulls));
    if (hero == "Zephyr") {
      std::printf(
          "               burns %d, at 4 Static %.0f%%, Tailwind up %.0f%%, "
          "%d Squalls to %d Gales\n",
          h.burns, 100.0f * h.full / std::max(1, h.pulls),
          100.0f * h.wind / std::max(1, h.pulls), h.squalls, h.gales);
    }
  }
  for (const auto& [pid, n] : enemies.packStats().interruptsBy) {
    std::printf("  interrupts by %s: %d\n", nameOf(pid).c_str(), n);
  }
  metrics.print();
  if (!opts.metrics.empty() && !writeMetrics(opts.metrics)) return 1;
  std::printf(
      "  damage to the crew by body: thug/enforcer/ringleader %.0f, "
      "hexer %.0f, hulk %.0f, pylon %.0f\n",
      abilities.crewDamageBy(Arena::EnemyKind::VenoxaridGrunt),
      abilities.crewDamageBy(Arena::EnemyKind::VenoxaridChanneler),
      abilities.crewDamageBy(Arena::EnemyKind::VenoxaridBehemoth),
      abilities.crewDamageBy(Arena::EnemyKind::VenoxaridHexTotem));
  for (auto& [id, p] : players) {
    if (p.characterId != 0) {
      std::printf("  %-10s max health %.0f\n", nameOf(id).c_str(), p.maxHealth);
    }
  }
  return walkRc ? walkRc : (metrics.balanced() ? 0 : 3);
}

int main(int argc, char** argv) {
  Options opts;
  unsigned seed = 7;
  int seeds = 0;
  bool checkCrew = false;
  bool checkRoles = false;
  bool checkRejoin = false;
  int packPulls = 0;
  bool instanceRoute = false;

  for (int i = 1; i < argc; i++) {
    std::string arg = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (arg == "--check-crew")
      checkCrew = true;
    else if (arg == "--check-rejoin")
      checkRejoin = true;
    else if (arg == "--check-roles")
      checkRoles = true;
    else if (arg == "--bots") {
      opts.botList = next();
      opts.botsSet = true;
    } else if (arg == "--legacy-arena")
      opts.legacyArena = true;
    else if (arg == "--no-brain") {
      opts.brain = false;
      opts.brainSet = true;
    } else if (arg == "--map")
      opts.mapPath = next();
    else if (arg == "--slow-tick-ms")
      opts.slowTickMs = std::atof(next().c_str());
    else if (arg == "--pilot") {
      const std::string setting = next();
      const auto delimiter = setting.find(':');
      const std::string name = setting.substr(0, delimiter);
      const std::string value =
          delimiter == std::string::npos ? "" : setting.substr(delimiter + 1);
      if (name.empty() || value.empty() || value.size() > 3 ||
          value.find_first_not_of("0123456789") != std::string::npos ||
          std::stoi(value) > 100) {
        std::fprintf(stderr, "Expected --pilot Name:0..100\n");
        return 2;
      }
      opts.pilotSkills[name] = std::stoi(value);
    } else if (arg == "--roaming-packs") {
      opts.roamingPacks = true;
    } else if (arg == "--no-prowlers") {
      opts.prowlers = false;
    } else if (arg == "--no-party-healing") {
      opts.partyHealing = false;
    } else if (arg == "--prevented-share") {
      opts.preventedShare = std::max(0.0f, std::stof(next()));
    } else if (arg == "--control-share") {
      opts.controlShare = std::max(0.0f, std::stof(next()));
    } else if (arg == "--save-score") {
      opts.saveScore = std::max(0, std::stoi(next()));
    } else if (arg == "--question-damage") {
      try {
        const std::string value = next();
        size_t parsed = 0;
        opts.questionDamageMult = std::stof(value, &parsed);
        if (parsed != value.size() || !std::isfinite(opts.questionDamageMult) ||
            opts.questionDamageMult <= 0.0f)
          throw std::invalid_argument("multiplier");
      } catch (const std::exception&) {
        std::fprintf(stderr,
                     "Expected a positive --question-damage multiplier\n");
        return 2;
      }
    } else if (arg == "--wound-refresh" || arg == "--wound-scale" ||
               arg == "--wound-cap" || arg == "--wound-cap-all") {
      const std::string value = next();
      int v = 0;
      try {
        size_t parsed = 0;
        v = std::stoi(value, &parsed);
        if (parsed != value.size() || v < 0 || v > 10)
          throw std::invalid_argument("wound");
      } catch (const std::exception&) {
        std::fprintf(stderr, "Expected 0|1 (or a cap 0..10) for %s\n",
                     arg.c_str());
        return 2;
      }
      if (arg == "--wound-refresh")
        opts.wound.refresh = v != 0;
      else if (arg == "--wound-scale")
        opts.wound.scales = v != 0;
      else if (arg == "--wound-cap")
        opts.wound.gruntCap = opts.wound.behemothCap = v;
      else
        opts.wound.gruntCap = opts.wound.behemothCap = opts.wound.otherCap = v;
    } else if (arg == "--enemy-damage") {
      try {
        const std::string value = next();
        size_t parsed = 0;
        opts.enemyDamage = std::stof(value, &parsed);
        if (parsed != value.size() || !std::isfinite(opts.enemyDamage) ||
            opts.enemyDamage <= 0.0f)
          throw std::invalid_argument("multiplier");
      } catch (const std::exception&) {
        std::fprintf(stderr, "Expected a positive --enemy-damage multiplier\n");
        return 2;
      }
    } else if (arg == "--rounds") {
      const std::string value = next();
      if (value.size() != 1 || value[0] < '1' ||
          value[0] > '0' + Arena::Tuning::ROUND_COUNT) {
        std::fprintf(stderr, "Expected --rounds 1..%d\n",
                     Arena::Tuning::ROUND_COUNT);
        return 2;
      }
      opts.rounds = value[0] - '0';
    } else if (arg == "--god")
      opts.god = true;
    else if (arg == "--suits")
      opts.suits = true;
    else if (arg == "--quiet")
      opts.quiet = true;
    else if (arg == "--matches")
      opts.matches = std::max(1, std::stoi(next()));
    else if (arg == "--minutes")
      opts.minutes = std::stof(next());
    else if (arg == "--seed")
      seed = static_cast<unsigned>(std::stoul(next()));
    else if (arg == "--seeds")
      seeds = std::max(1, std::stoi(next()));
    else if (arg == "--expect")
      opts.expect = next();
    else if (arg == "--juggernaut")
      opts.juggernaut = true;
    else if (arg == "--no-questions")
      opts.noQuestions = true;
    else if (arg == "--behemoth") {
      opts.juggernaut = true;
      opts.trialKind = Arena::EnemyKind::VenoxaridBehemoth;
    } else if (arg == "--warden") {
      opts.juggernaut = true;
      opts.trialKind = Arena::EnemyKind::VenoxaridWarden;
    } else if (arg == "--diver") {
      opts.juggernaut = true;
      opts.trialKind = Arena::EnemyKind::VenoxaridDiver;
    } else if (arg == "--channeler") {
      opts.juggernaut = true;
      opts.trialKind = Arena::EnemyKind::VenoxaridChanneler;
    } else if (arg == "--idle")
      opts.idle = next();
    else if (arg == "--preset") {
      // Name=Build: a build's name or its number in the spec (1..18).
      const std::string setting = next();
      const auto eq = setting.find('=');
      const std::string name = setting.substr(0, eq);
      const std::string which =
          eq == std::string::npos ? "" : setting.substr(eq + 1);
      int build = CpuBuilds::findBuild(which.c_str());
      if (build < 0 && !which.empty() && which.size() <= 2 &&
          which.find_first_not_of("0123456789") == std::string::npos) {
        build = std::stoi(which) - 1;
      }
      if (name.empty() || build < 0 || build >= CpuBuilds::buildCount()) {
        std::fprintf(stderr, "Expected --preset Name=Build (name or 1..%d)\n",
                     CpuBuilds::buildCount());
        return 2;
      }
      opts.presets[name] = build;
    } else if (arg == "--bare")
      opts.bare.insert(next());
    else if (arg == "--tier3-cap")
      Arena::setSuitTier3Cap(std::stoi(next()));
    else if (arg == "--hv-max")
      Infusions::setHybridVigorMaxCount(std::stoi(next()));
    else if (arg == "--pack")
      packPulls = std::max(1, std::stoi(next()));
    else if (arg == "--brain") {
      opts.brain = true;
      opts.brainSet = true;
    } else if (arg == "--human")
      opts.human = next();
    else if (arg == "--snapshot")
      opts.snapshot = next();
    else if (arg == "--camp")
      opts.camp = true;
    else if (arg == "--metrics")
      opts.metrics = next();
    else if (arg == "--sfx-log")
      opts.sfxLog = next();
    else if (arg == "--sfx-listener")
      opts.sfxListener = next();
    else if (arg == "--instance")
      instanceRoute = true;  // the default now
    else if (arg == "--walk")
      opts.walk = true;
  }

  Logger::init();
  spdlog::set_level(spdlog::level::warn);
  ItemRegistry::instance().loadFromCSV("assets/items.csv");

  if (checkCrew) return checkManagedCrew() ? 0 : 1;
  if (checkRoles) return checkRolePilots() ? 0 : 1;
  if (checkRejoin) return checkRejoinMidPull() ? 0 : 1;
  if (packPulls > 0) return runPackTrials(opts, seed, packPulls);
  // The default is the mode the team plays: instance runs with the crew
  // brain (docs/design/SIM_METRICS.md). The old arena match, three rounds and a
  // boss, is --legacy-arena.
  (void)instanceRoute;  // --instance is the default now; kept for old command
                        // lines
  if (!opts.legacyArena) {
    if (opts.juggernaut || opts.noQuestions || opts.rounds != 0 ||
        opts.matches != 1 || opts.roamingPacks || !opts.prowlers ||
        !opts.expect.empty()) {
      std::fprintf(stderr,
                   "--juggernaut/--behemoth/--warden/--diver/--channeler, "
                   "--no-questions, --rounds, --matches, --roaming-packs, "
                   "--no-prowlers and --expect belong to the old arena "
                   "match: add --legacy-arena\n");
      return 2;
    }
    MatchDirector::instanceMode = true;
    if (!opts.botsSet) opts.botList = "Volgore,Isaac,Mina,Zephyr";
    if (!opts.brainSet) opts.brain = true;
    if (opts.mapPath == "assets/maps/arena.tmx") {
      opts.mapPath = INSTANCE_MAP;
    }
    if (seeds == 0) return runInstanceRoute(opts, seed);
    return runRouteBatch(opts, seed, seeds);
  }

  if (seeds == 0) {
    RunStats stats;
    return runMatch(opts, seed, stats);
  }

  opts.quiet = true;
  opts.batch = true;
  opts.matches = 1;
  std::vector<RunStats> runs;
  int failures = 0;
  for (int k = 0; k < seeds; k++) {
    // Each run builds its own server; drop the last one's subscribers.
    EventBus::instance().clear();
    RunStats stats;
    const auto seedStart = std::chrono::steady_clock::now();
    const int rc = runMatch(opts, seed + static_cast<unsigned>(k), stats);
    // Progress on stderr, so a long batch never looks hung.
    std::fprintf(stderr, "seed %u (%d/%d) done in %.1f s\n",
                 seed + static_cast<unsigned>(k), k + 1, seeds,
                 std::chrono::duration<double>(
                     std::chrono::steady_clock::now() - seedStart)
                     .count());
    if (rc != 0) {
      std::fprintf(stderr, "seed %u: match did not finish\n",
                   seed + static_cast<unsigned>(k));
      failures++;
      continue;
    }
    runs.push_back(std::move(stats));
  }
  if (runs.empty()) return 1;
  printTable(opts, seed, runs);
  return failures == 0 ? 0 : 1;
}
