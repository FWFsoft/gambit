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
// Usage:
//   ArenaSim [--bots Suds,Gravon,Isaac,Zephyr] [--map assets/maps/arena.tmx]
//            [--god] [--minutes 20] [--seed N] [--quiet] [--expect victory]
//            [--matches N]  (play N matches in a row on one server; maps with
//                            several crash sites land somewhere new each time)
//            [--juggernaut] (issue #111: a Juggernaut near the ship each
//                            round, another 6 s after each kill; the bots
//                            focus it; reports how each one went)
//            [--behemoth]   (issue #109: the same for a Behemoth, 900 px
//                            from the ship; the Defender bot body-blocks
//                            it; reports ship damage and hold time)
//            [--channeler]  (issue #110: a Channeler and four grunts 500 px
//                            out each round; the Playmaker bot goes for
//                            its cast; reports rallies stopped/finished)
//            [--idle Name]  (that bot follows the crew but never attacks
//                            or blocks: "what if this archetype idles?")
//            [--seeds N]    (balance table, issue #113: play one match on
//                            each of N seeds, starting at --seed, and print
//                            per-hero averages; implies --quiet)
//
// Exit code is non-zero if the match does not finish in time, or if
// --expect is given and the result differs.

#include <spdlog/spdlog.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "ClickOrders.h"
#include "WalkBlocker.h"
#include "CollisionSystem.h"
#include "EnemySystem.h"
#include "EventBus.h"
#include "InMemoryChannel.h"
#include "ItemRegistry.h"
#include "Logger.h"
#include "MatchDirector.h"
#include "NetworkProtocol.h"
#include "NetworkServer.h"
#include "ServerGameState.h"
#include "TiledMap.h"
#include "WorldConfig.h"
#include "config/TimingConfig.h"
#include "transport/InMemoryServerTransport.h"

namespace {

struct Bot {
  uint32_t id = 0;
  uint32_t characterId = 0;
  std::string name;
  uint32_t inputSequence = 1;
  bool sentCharacter = false;
  float chargeHeldMs = 0.0f;
  float wanderAngle = 0.0f;
  float wanderTimerMs = 0.0f;
  float slotTimerMs = 0.0f;
  bool gaveSuit = false;  // --suits: handed out once the match is on
  // Kits with an auto-attack fight through the same click orders a classic
  // player gives (ClickOrders.h): walk into range, name the target.
  Orders::Order order;
  float lastAttackCooldownMs = 0.0f;  // counts auto-attack swings
  bool idle = false;      // --idle: moves with the crew, never attacks
  // stats
  int abilityCasts[Arena::SLOT_COUNT] = {0, 0, 0, 0, 0};
};

uint32_t characterIdByName(const std::string& name) {
  static const std::map<std::string, uint32_t> ids = {
      {"Suds", Arena::CharacterId::Suds},
      {"Gravon", Arena::CharacterId::Gravon},
      {"Isaac", Arena::CharacterId::Isaac},
      {"Zephyr", Arena::CharacterId::Zephyr},
      {"Mina", Arena::CharacterId::Mina},
      {"Volgore", Arena::CharacterId::Volgore},
      {"Wade", Arena::CharacterId::Wade},
      {"Nolan", Arena::CharacterId::Nolan},
      {"Nyx", Arena::CharacterId::Nyx},
      {"Presidente", Arena::CharacterId::Presidente},
      {"Kade", Arena::CharacterId::Kade},
      {"Jeff", Arena::CharacterId::Jeff},
  };
  auto it = ids.find(name);
  return it == ids.end() ? 0 : it->second;
}

void sendPacket(uint32_t clientId, const std::vector<uint8_t>& data) {
  EventBus::instance().publish(
      NetworkPacketReceivedEvent{clientId, data.data(), data.size()});
}

float dist(float x0, float y0, float x1, float y1) {
  return std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
}

// How close a character wants to be to what it is hitting.
float preferredRange(uint32_t characterId) {
  switch (characterId) {
    case Arena::CharacterId::Gravon:
      return 85.0f;
    case Arena::CharacterId::Wade:
      return 60.0f;
    case Arena::CharacterId::Nolan:
      return 70.0f;
    case Arena::CharacterId::Presidente:
      return 70.0f;
    case Arena::CharacterId::Volgore:
      return 75.0f;
    case Arena::CharacterId::Isaac:
      return 170.0f;
    case Arena::CharacterId::Suds:
      return 260.0f;
    case Arena::CharacterId::Nyx:
      return 240.0f;
    case Arena::CharacterId::Zephyr:
      return 250.0f;
    case Arena::CharacterId::Mina:
      return 330.0f;
    default:
      return 150.0f;
  }
}

class Simulation {
 public:
  Simulation(const std::string& mapPath, unsigned seed) : rng(seed) {
    channel = createInMemoryChannel();
    server = std::make_unique<NetworkServer>(
        std::make_unique<InMemoryServerTransport>(channel));
    server->initialize("sim", 0);

    bool loaded = map.load(mapPath);
    if (!loaded) {
      std::fprintf(stderr, "failed to load map %s\n", mapPath.c_str());
      std::exit(2);
    }
    collision = std::make_unique<CollisionSystem>(map.getCollisionShapes(),
                                                    &map.terrain());
    WorldConfig world(map.getWorldWidth(), map.getWorldHeight(),
                      collision.get(), &map);
    state = std::make_unique<ServerGameState>(server.get(), world);
  }

  void addBot(const std::string& name) {
    Bot bot;
    bot.id = static_cast<uint32_t>(bots.size() + 1);
    bot.name = name;
    bot.characterId = characterIdByName(name);
    bot.wanderAngle = std::uniform_real_distribution<float>(0, 6.28f)(rng);
    bots.push_back(bot);
    EventBus::instance().publish(ClientConnectedEvent{bot.id});
  }

  void setGodMode() { godMode = true; }
  // --suits: every bot starts with one of every infusion at every grade,
  // so the graded effects run in real fights.
  void setFullSuits() { fullSuits = true; }
  void setIdle(const std::string& name) {
    for (Bot& bot : bots) bot.idle = bot.idle || bot.name == name;
  }

  void step() {
    for (Bot& bot : bots) driveBot(bot);
    EventBus::instance().publish(
        UpdateEvent{Config::Timing::TARGET_DELTA_MS, tick++});
    drainOutbound();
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
  // The same path finding a classic player's clicks get.
  std::unique_ptr<WalkBlocker> walkBlocker;
  std::unique_ptr<ServerGameState> state;
  std::vector<Bot> bots;
  std::mt19937 rng;
  uint64_t tick = 0;
  bool godMode = false;
  bool fullSuits = false;
  uint64_t outboundBytes = 0;
  uint64_t outboundPackets = 0;
  std::map<int, uint64_t> typeBytes;

  void drainOutbound() {
    // Nothing reads the "client" side; tally it for bandwidth numbers.
    while (channel->hasServerToClient()) {
      auto message = channel->popServerToClient();
      if (message.empty()) break;
      outboundBytes += message.size();
      outboundPackets++;
      typeBytes[message[0]] += message.size();
    }
  }

  // Isaac's Lifeline needs an anchor: a rock in reach on the way to the
  // fight, else a hurt ally in reach.
  void lifelineAim(const Player& me, const Enemy& target,
                   ClientInputPacket& input) {
    const float reach = Arena::Tuning::LIFELINE_RANGE - 10.0f;
    float best = 1e9f;
    for (const CollisionShape& shape : collision->getShapes()) {
      if (!CollisionSystem::isTerrain(shape)) continue;
      float fx, fy;
      CollisionSystem::closestPoint(shape.aabb, me.x, me.y, fx, fy);
      if (dist(me.x, me.y, fx, fy) > reach) continue;
      float score = dist(fx, fy, target.x, target.y);
      if (score < best) {
        best = score;
        input.aimX = fx;
        input.aimY = fy;
      }
    }
    if (best < 1e9f) return;
    for (const auto& [id, ally] : state->getPlayers()) {
      if (id == me.id || !ally.isAlive()) continue;
      if (dist(me.x, me.y, ally.x, ally.y) > reach) continue;
      input.aimX = ally.x;
      input.aimY = ally.y;
      return;
    }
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

    // Between fights: slot whatever was picked up, then ready up.
    if (phase != Arena::MatchPhase::Round &&
        phase != Arena::MatchPhase::BossFight) {
      bot.slotTimerMs -= dtMs;
      if (bot.slotTimerMs <= 0.0f) {
        bot.slotTimerMs = 300.0f;
        bool slotted = false;
        // Core first, then a random node in any tree that takes the item.
        // When nothing fits, combine a pair to reach deeper tiers.
        const Arena::SuitSlots suit = me.suitSlots();
        const int maxTier = Arena::suitTierCap(director.round());
        // Each bot favours its own genus first, so all four get played.
        const int favourite = static_cast<int>(bot.id % Arena::GENUS_COUNT);
        for (int k = 0; k < Arena::GENUS_COUNT && !slotted; k++) {
          int g = (k + favourite) % Arena::GENUS_COUNT;
          Arena::Genus genus = static_cast<Arena::Genus>(g + 1);
          for (int p = 0; p < Arena::PART_COUNT && !slotted; p++) {
            for (int grade = 1; grade <= Arena::GRADE_COUNT && !slotted;
                 grade++) {
              if (me.infusionInventory[g][p][grade - 1] == 0) continue;
              std::vector<int> fits;
              if (me.coreGenus == Arena::Genus::None) {
                fits.push_back(Arena::CORE_NODE);
              } else {
                for (int n = 0; n < Arena::suitNodeCount(); n++) {
                  if (Arena::slotBlock(suit, n, genus, grade, maxTier) ==
                      Arena::SlotBlock::None) {
                    fits.push_back(n);
                  }
                }
              }
              if (fits.empty()) continue;
              int pick = std::uniform_int_distribution<int>(
                  0, static_cast<int>(fits.size()) - 1)(rng);
              InfusionSlotPacket slot;
              slot.genus = static_cast<uint8_t>(g + 1);
              slot.part = static_cast<uint8_t>(p);
              slot.grade = static_cast<uint8_t>(grade);
              slot.node = static_cast<uint8_t>(fits[pick]);
              sendPacket(bot.id, serialize(slot));
              slotted = true;
            }
          }
        }
        for (int g = 0; g < Arena::GENUS_COUNT && !slotted; g++) {
          Arena::Genus genus = static_cast<Arena::Genus>(g + 1);
          for (int grade = 1; grade < Arena::GRADE_COUNT && !slotted; grade++) {
            if (!Arena::canCombine(me.ascendedGenus, genus, grade)) continue;
            int parts[2], found = 0;
            for (int p = 0; p < Arena::PART_COUNT && found < 2; p++) {
              for (int k = 0;
                   k < me.infusionInventory[g][p][grade - 1] && found < 2;
                   k++) {
                parts[found++] = p;
              }
            }
            if (found < 2) continue;
            InfusionCombinePacket combine;
            combine.genus = static_cast<uint8_t>(g + 1);
            combine.grade = static_cast<uint8_t>(grade);
            combine.targetPart = static_cast<uint8_t>(parts[0]);
            combine.otherPart = static_cast<uint8_t>(parts[1]);
            sendPacket(bot.id, serialize(combine));
            slotted = true;
          }
        }
        if (!slotted && !me.ready) {
          PlayerReadyPacket ready;
          sendPacket(bot.id, serialize(ready));
        }
      }
    }

    ClientInputPacket input;
    input.inputSequence = bot.inputSequence++;
    input.moveLeft = input.moveRight = input.moveUp = input.moveDown = false;
    input.aimX = me.x + 50.0f;
    input.aimY = me.y;

    bool fighting = (phase == Arena::MatchPhase::Round ||
                     phase == Arena::MatchPhase::BossFight) &&
                    me.isAlive() && me.characterId != 0;
    if (fighting) {
      MatchStatePacket match = director.buildState();
      float shipX = match.shipX, shipY = match.shipY;
      float shipDist = dist(me.x, me.y, shipX, shipY);

      // Nearest living enemy, but a Juggernaut or Behemoth in reach is
      // the crew's focus: it is the question on the field.
      const Enemy* target = nullptr;
      float targetDist = 1e9f;
      const Enemy* juggernaut = nullptr;
      float juggernautDist = 900.0f;
      const Enemy* behemoth = nullptr;
      for (const auto& [id, enemy] : state->getEnemySystem()->getEnemies()) {
        if (enemy.state == EnemyState::Dead) continue;
        float d = dist(me.x, me.y, enemy.x, enemy.y) - enemy.radius;
        if (d < targetDist) {
          targetDist = d;
          target = &enemy;
        }
        if ((enemy.type == Arena::EnemyKind::VenoxaridJuggernaut ||
             enemy.type == Arena::EnemyKind::VenoxaridBehemoth) &&
            d < juggernautDist) {
          juggernautDist = d;
          juggernaut = &enemy;
        }
        if (enemy.type == Arena::EnemyKind::VenoxaridBehemoth) {
          behemoth = &enemy;
        }
      }
      if (juggernaut) {
        target = juggernaut;
        targetDist = juggernautDist;
      }
      // The Playmaker goes for a Channeler getting ready to rally or
      // casting it (issue #110); the rest fight the pack in front of it.
      const Arena::KitInfo* playKit = Arena::kitInfo(me.characterId);
      if (playKit && playKit->archetype == Arena::Archetype::Playmaker) {
        for (const auto& [id, enemy] : state->getEnemySystem()->getEnemies()) {
          if (enemy.state == EnemyState::Dead ||
              enemy.type != Arena::EnemyKind::VenoxaridChanneler ||
              !(enemy.channeling || enemy.plantMs >= 0.0f)) {
            continue;
          }
          float d = dist(me.x, me.y, enemy.x, enemy.y) - enemy.radius;
          if (d < 900.0f) {
            target = &enemy;
            targetDist = d;
          }
        }
      }

      // Somebody has to answer when raiders reach the ship: the bot with
      // the lowest id that is still standing peels off to defend it.
      const Enemy* raider = nullptr;
      for (const auto& [id, enemy] : state->getEnemySystem()->getEnemies()) {
        if (enemy.state == EnemyState::Dead || !enemy.targetShip) continue;
        if (dist(enemy.x, enemy.y, shipX, shipY) < 260.0f) raider = &enemy;
      }
      if (raider) {
        uint32_t defender = 0;
        for (const auto& [id, other] : players) {
          if (other.characterId != 0 && other.isAlive() &&
              (defender == 0 || id < defender)) {
            defender = id;
          }
        }
        if (defender == me.id) {
          target = raider;
          targetDist = dist(me.x, me.y, raider->x, raider->y) - raider->radius;
        }
      }

      const bool autoAttack = Arena::hasAutoAttack(me.characterId);
      float range = autoAttack ? Arena::attackRange(me.characterId, me.resource)
                               : preferredRange(me.characterId);
      float goalX = me.x, goalY = me.y;
      bool hasGoal = false;
      bool engaging = false;

      // The Defender stands in a Behemoth's path to the ship (issue #109),
      // unless it is winded and there is nothing to hold.
      const Arena::KitInfo* myKit = Arena::kitInfo(me.characterId);
      bool blocking = behemoth && !bot.idle && myKit &&
                      myKit->archetype == Arena::Archetype::Defender &&
                      behemoth->bracedMs <= 0.0f &&
                      dist(me.x, me.y, behemoth->x, behemoth->y) < 1400.0f;
      float blockX = 0.0f, blockY = 0.0f;
      if (blocking) {
        float bx = shipX - behemoth->x, by = shipY - behemoth->y;
        float bd = std::max(1.0f, std::sqrt(bx * bx + by * by));
        float gap = behemoth->radius + Arena::Tuning::PLAYER_RADIUS + 2.0f;
        blockX = behemoth->x + bx / bd * gap;
        blockY = behemoth->y + by / bd * gap;
        target = behemoth;
        targetDist = dist(me.x, me.y, behemoth->x, behemoth->y) -
                     behemoth->radius;
      }

      // A downed ally nearby is worth a detour.
      const Player* downed = nullptr;
      for (const auto& [id, other] : players) {
        if (id != me.id && other.characterId != 0 && other.isDead() &&
            dist(me.x, me.y, other.x, other.y) < 500.0f) {
          downed = &other;
        }
      }

      bool mustReturn = phase == Arena::MatchPhase::Round &&
                        (match.timeRemaining < 12.0f + shipDist / 200.0f ||
                         shipDist > match.zoneRadius - 110.0f ||
                         me.scrapCarried >= Arena::Tuning::SCRAP_HEAVY_LOAD);
      if (phase == Arena::MatchPhase::BossFight &&
          shipDist > match.zoneRadius - 110.0f) {
        mustReturn = true;
      }

      // Hurt: fall back to the ship to patch up.
      bool retreating = phase == Arena::MatchPhase::Round &&
                        me.health < me.maxHealth * 0.35f && shipDist > 200.0f;
      if (retreating) mustReturn = true;

      if (mustReturn) {
        goalX = shipX;
        goalY = shipY + 60.0f;
        hasGoal = shipDist > 120.0f;
      } else if (blocking) {
        goalX = blockX;
        goalY = blockY;
        hasGoal = dist(me.x, me.y, goalX, goalY) > 6.0f;
      } else if (downed) {
        goalX = downed->x;
        goalY = downed->y;
        hasGoal = dist(me.x, me.y, goalX, goalY) > 30.0f;
      } else if (target && (targetDist < 700.0f || target == raider)) {
        engaging = true;
        if (targetDist > range) {
          goalX = target->x;
          goalY = target->y;
          hasGoal = true;
        } else if (targetDist < range * 0.5f && range > 120.0f) {
          // Ranged characters back off.
          goalX = me.x - (target->x - me.x);
          goalY = me.y - (target->y - me.y);
          hasGoal = true;
        }
      } else {
        // Wander the zone looking for a fight.
        bot.wanderTimerMs -= dtMs;
        if (bot.wanderTimerMs <= 0.0f) {
          bot.wanderTimerMs = 4000.0f;
          bot.wanderAngle =
              std::uniform_real_distribution<float>(0, 6.28f)(rng);
        }
        float roam = std::min(700.0f, match.zoneRadius * 0.55f);
        goalX = shipX + std::cos(bot.wanderAngle) * roam;
        goalY = shipY + std::sin(bot.wanderAngle) * roam;
        hasGoal = dist(me.x, me.y, goalX, goalY) > 40.0f;
      }

      if (hasGoal) {
        float dx = goalX - me.x;
        float dy = goalY - me.y;
        if (dx > 12.0f) input.moveRight = true;
        if (dx < -12.0f) input.moveLeft = true;
        if (dy > 12.0f) input.moveDown = true;
        if (dy < -12.0f) input.moveUp = true;
      }

      if (autoAttack && engaging) {
        // Attack order on the target: the steering replaces the walk.
        std::vector<Orders::Foe> foes;
        for (const auto& [id, enemy] : state->getEnemySystem()->getEnemies()) {
          if (enemy.state == EnemyState::Dead) continue;
          foes.push_back({id, enemy.x, enemy.y, enemy.radius});
        }
        // Stay on the enemy being fought while it lives and is in reach, as
        // a player would: switching mid-swing cancels the swing.
        const Orders::Foe* current =
            bot.order.kind == Orders::Kind::Attack
                ? Orders::findFoe(foes, bot.order.targetId)
                : nullptr;
        bool keep = current && target != raider &&
                    Orders::distance(me.x, me.y, current->x, current->y) -
                            current->radius <=
                        range + Arena::Tuning::ATTACK_RANGE_SLACK;
        if (!keep && (bot.order.kind != Orders::Kind::Attack ||
                      bot.order.targetId != target->id)) {
          bot.order = Orders::attack(target->id);
        }
        if (!walkBlocker && collision) {
          walkBlocker = std::make_unique<WalkBlocker>(
              collision.get(), Config::Player::RADIUS + 4.0f);
        }
        Path::BlockedFn blocked;
        if (walkBlocker) {
          blocked = [this](float x, float y) { return (*walkBlocker)(x, y); };
        }
        Orders::Steer steer = Orders::step(bot.order, me.x, me.y, range, foes,
                                           walkBlocker ? &blocked : nullptr);
        if (me.swingReleaseMs > 0.0f) Orders::holdForSwing(bot.order, steer);
        input.moveLeft = input.moveRight = input.moveUp = input.moveDown =
            false;
        input.moveX = MovementInput::toPacketAxis(steer.dirX);
        input.moveY = MovementInput::toPacketAxis(steer.dirY);
        input.attackTargetId = steer.attackTargetId;
      } else {
        bot.order = Orders::Order{};
      }

      if (target) {
        input.aimX = target->x;
        input.aimY = target->y;
        bool inRange = targetDist <= range + 60.0f;
        bool close = targetDist <= range + 160.0f;

        if (inRange && !autoAttack) input.buttons |= InputButtons::Primary;

        // Hold the charged ability for a beat, then release.
        const Arena::KitInfo* kit = Arena::kitInfo(me.characterId);
        bool secondaryReady = me.cooldownMs[1] <= 0.0f;
        bool holding = me.chargeSlot == 1;
        if (kit && (holding || (secondaryReady && close))) {
          float holdFor = kit->abilities[1].mode == Arena::AbilityMode::Channel
                              ? 1500.0f
                              : kit->abilities[1].maxChargeMs * 0.7f;
          if (me.characterId == Arena::CharacterId::Isaac) {
            lifelineAim(me, *target, input);
          }
          if (bot.chargeHeldMs < holdFor) {
            input.buttons |= InputButtons::Secondary;
            input.buttons &= ~InputButtons::Primary;
            bot.chargeHeldMs += dtMs;
          } else {
            bot.chargeHeldMs = 0.0f;  // release this tick
          }
        } else {
          bot.chargeHeldMs = 0.0f;
        }

        if (close && me.cooldownMs[2] <= 0.0f && tick % 7 == 0) {
          input.buttons |= InputButtons::Special;
        }
        if (me.cooldownMs[3] <= 0.0f && tick % 11 == 0 &&
            (close || me.health < me.maxHealth * 0.4f)) {
          input.buttons |= InputButtons::Mobility;
        }
        if (me.coreGenus != Arena::Genus::None && me.cooldownMs[4] <= 0.0f &&
            targetDist < 180.0f && tick % 13 == 0) {
          input.buttons |= InputButtons::Core;
        }
      }
    }

    if (bot.idle) {
      input.buttons = 0;
      input.attackTargetId = 0;  // auto-attackers too
    }
    for (int slot = 0; slot < Arena::SLOT_COUNT; slot++) {
      uint8_t bit = static_cast<uint8_t>(1u << slot);
      if ((input.buttons & bit) && !(me.buttons & bit)) bot.abilityCasts[slot]++;
    }
    // An auto-attack has no press: count the swings (its cooldown starting).
    if (Arena::hasAutoAttack(me.characterId)) {
      if (me.cooldownMs[0] > bot.lastAttackCooldownMs) bot.abilityCasts[0]++;
      bot.lastAttackCooldownMs = me.cooldownMs[0];
    }
    sendPacket(bot.id, serialize(input));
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
  float underHalfSec = 0.0f;  // alive, in a fight, below half health
  int downs = 0;
  // Health lost, sampled every tick: every source counts (hits, damage
  // over time, going down), shields do not.
  float hpLost = 0.0f;
  float lastHealth = -1.0f;
  float healingGiven = 0.0f;  // to other heroes
  float selfHealing = 0.0f;
  float questionDamage = 0.0f;  // dealt to the trial kind (--juggernaut...)
};

// --juggernaut / --behemoth: how each one went.
struct JuggernautTrial {
  uint32_t id = 0;
  float spawnedAt = 0.0f;  // game seconds
  float lowest = 1.0f;     // lowest health fraction it reached
  bool killed = false;
  bool done = false;
  float lifeSec = 0.0f;    // until killed, or until the round took it
  float shipDamageAtSpawn = 0.0f;  // the kind's ship damage tally then
  float shipDamage = 0.0f;  // it did to the ship, after hull armour
  float heldSec = 0.0f;     // Behemoth: time a blocker held it
  // Channeler: its rallies.
  int casts = 0, interrupted = 0, completed = 0;
};

struct RunStats {
  Arena::MatchPhase result = Arena::MatchPhase::Lobby;
  float seconds = 0.0f;
  float combatSec = 0.0f;  // rounds and the boss fight
  float deadSec = 0.0f;    // of that, no enemy near any living hero
  // Threat (issue #106), in enemy-seconds: enemies fighting a hero after
  // being hit, how much of that on whoever hit them hardest lately, and of
  // the rest, how much on a Defender (who makes 1.5x threat).
  float threatSec = 0.0f, onHardestSec = 0.0f, onDefenderSec = 0.0f;
  std::vector<HeroStats> heroes;
  std::vector<JuggernautTrial> juggernauts;
  float nextJuggernautAt = -1.0f;  // game seconds; <0 = none queued
  int juggernautRound = 0;
};

// "Near" for dead time: about half a screen.
constexpr float DEAD_TIME_RANGE = 600.0f;

struct Options {
  std::string botList = "Suds,Gravon,Isaac,Zephyr";
  std::string mapPath = "assets/maps/arena.tmx";
  std::string expect;
  bool god = false;
  bool suits = false;
  bool quiet = false;
  bool batch = false;  // --seeds: only the table is printed
  bool juggernaut = false;  // --juggernaut or --behemoth: trials of trialKind
  Arena::EnemyKind trialKind = Arena::EnemyKind::VenoxaridJuggernaut;
  std::string idle;
  int matches = 1;
  float minutes = 20.0f;
};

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
  bool anyNear = false;
  const auto& enemies = sim.game().getEnemySystem()->getEnemies();
  for (const Bot& bot : bots) {
    const auto& players = sim.game().getPlayers();
    auto it = players.find(bot.id);
    if (it == players.end()) continue;
    const Player& hero = it->second;
    HeroStats& stats = out.heroes[bot.id - 1];
    if (stats.lastHealth >= 0.0f && hero.health < stats.lastHealth) {
      stats.hpLost += stats.lastHealth - hero.health;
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
      if (dist(hero.x, hero.y, enemy.x, enemy.y) <= DEAD_TIME_RANGE) {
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
  bool laned = behemoth || channeler;
  float x = sim.game().getShipX() + (laned ? std::cos(lane) * away : 0.0f);
  float y = sim.game().getShipY() + (laned ? std::sin(lane) * away : away);
  sim.game().getAbilitySystem()->clampToWorld(x, y);
  t.id = enemies.spawn(kind, x, y);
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
  const char* plural = behemoth    ? "Behemoths"
                       : channeler ? "Channelers"
                                   : "Juggernauts";
  float killTime = 0.0f, survivorLowest = 0.0f;
  float shipDamage = 0.0f, held = 0.0f;
  int casts = 0, interrupted = 0, completed = 0;
  for (const RunStats& r : runs) {
    for (const JuggernautTrial& t : r.juggernauts) {
      spawned++;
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
    std::printf("  each did %.0f ship damage on average (hull %.0f at tier 0) "
                "and was held %.1f s\n",
                shipDamage / spawned, Arena::Tuning::SHIP_TIER_MAX_HEALTH[0],
                held / spawned);
  }
  if (channeler && casts > 0) {
    int other = casts - interrupted - completed;
    std::printf("  rallies: %d begun, %d interrupted (%.0f%%), %d finished "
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

// The batch table: per-hero means over every seed, then the crew.
void printTable(const Options& opts, unsigned firstSeed,
                const std::vector<RunStats>& runs) {
  const size_t n = runs.size();
  assert(n > 0);
  const size_t heroCount = runs[0].heroes.size();
  int wins = 0;
  float seconds = 0.0f, combat = 0.0f, dead = 0.0f;
  for (const RunStats& r : runs) {
    wins += r.result == Arena::MatchPhase::Victory;
    seconds += r.seconds;
    combat += r.combatSec;
    dead += r.deadSec;
  }
  std::printf("ArenaSim batch: %s, %zu seeds (%u..%u), map %s%s%s\n",
              opts.botList.c_str(), n, firstSeed,
              firstSeed + static_cast<unsigned>(n) - 1, opts.mapPath.c_str(),
              opts.god ? ", god mode" : "", opts.suits ? ", full suits" : "");
  std::printf("Per hero, mean per match:\n\n");
  std::printf("%-11s %-9s %10s %6s %9s %9s %8s %9s\n", "hero", "role",
              "<half hp s", "downs", "hp lost", "heal out", "heal %",
              "self heal");
  float crewTaken = 0.0f, crewHealed = 0.0f;
  for (size_t h = 0; h < heroCount; h++) {
    float under = 0, taken = 0, healed = 0, self = 0;
    int downs = 0;
    for (const RunStats& r : runs) {
      const HeroStats& s = r.heroes[h];
      under += s.underHalfSec;
      downs += s.downs;
      taken += s.hpLost;
      healed += s.healingGiven;
      self += s.selfHealing;
    }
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
    std::printf("%-11s %-9s %10.1f %6.2f %9.0f %9.0f %7.1f%% %9.0f\n",
                first.name.c_str(), first.archetype, under / n,
                static_cast<float>(downs) / n, taken / n, healed / n,
                othersTaken > 0.0f ? 100.0f * healed / othersTaken : 0.0f,
                self / n);
  }
  std::printf("\nCrew: %d/%zu victories, %.0f s per match, %.0f s in fights, "
              "healing covers %.1f%% of health lost\n",
              wins, n, seconds / n, combat / n,
              crewTaken > 0.0f ? 100.0f * crewHealed / crewTaken : 0.0f);
  std::printf("Dead time: %.1f s per match (%.1f%% of fighting time with no "
              "enemy within %.0f px of any hero)\n",
              dead / n, combat > 0.0f ? 100.0f * dead / combat : 0.0f,
              DEAD_TIME_RANGE);
  if (!opts.idle.empty()) std::printf("Idle (never attacks): %s\n", opts.idle.c_str());
  if (opts.juggernaut) printJuggernauts(runs, opts.trialKind);
  float threatSec = 0.0f, onHardest = 0.0f, onDefender = 0.0f;
  for (const RunStats& r : runs) {
    threatSec += r.threatSec;
    onHardest += r.onHardestSec;
    onDefender += r.onDefenderSec;
  }
  if (threatSec > 0.0f) {
    std::printf("Threat: enemies that had been hit fought whoever hit them "
                "hardest %.0f%% of the time; %.0f%% of the rest was on a "
                "Defender\n",
                100.0f * onHardest / threatSec,
                threatSec > onHardest
                    ? 100.0f * onDefender / (threatSec - onHardest)
                    : 0.0f);
  }
  std::printf("Not measured yet: setup credit and plays (needs #120).\n");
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
  if (opts.god) sim.setGodMode();
  if (opts.suits) sim.setFullSuits();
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

  MatchDirector& director = *sim.game().getMatchDirector();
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

  while (sim.ticks() < maxTicks) {
    sim.step();
    Arena::MatchPhase phase = director.phase();
    peakEnemies =
        std::max(peakEnemies, sim.game().getEnemySystem()->livingCount());
    sampleTick(sim, phase, out);
    if (opts.juggernaut) juggernautTick(sim, phase, opts.trialKind, out);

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
        std::printf("ERROR: the ship moved mid-match (%s): (%.0f, %.0f) -> "
                    "(%.0f, %.0f)\n",
                    phaseName(phase), matchShipX, matchShipY, st.shipX,
                    st.shipY);
        finaleMoved = true;
        matchShipX = st.shipX;
        matchShipY = st.shipY;
      }
      if (phase == Arena::MatchPhase::BossFight && lastPhase != phase) {
        for (const auto& [id, player] : sim.game().getPlayers()) {
          if (player.characterId == 0) continue;
          if (std::hypot(player.x - st.shipX, player.y - st.shipY) > 400.0f) {
            std::printf("ERROR: p%u starts the finale %.0f px from the ship\n",
                        id, std::hypot(player.x - st.shipX,
                                       player.y - st.shipY));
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
          std::printf("ERROR: the Matriarch arrives outside the ship's shield\n");
          finaleMoved = true;
        }
      }
    }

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
  for (const Bot& bot : sim.allBots()) {
    const Player& player = sim.game().getPlayers().at(bot.id);
    if (out.heroes.size() < bot.id) out.heroes.resize(bot.id);
    HeroStats& hero = out.heroes[bot.id - 1];
    hero.name = bot.name;
    const Arena::KitInfo* kit = Arena::kitInfo(bot.characterId);
    hero.archetype = kit ? Arena::archetypeName(kit->archetype) : "?";
    hero.downs = player.deaths;
    const auto& tallies = sim.game().getAbilitySystem()->tallies();
    auto t = tallies.find(bot.id);
    if (t != tallies.end()) {
      hero.healingGiven = t->second.healingGiven;
      hero.selfHealing = t->second.selfHealing;
      hero.questionDamage =
          t->second.damageDealt[static_cast<int>(opts.trialKind)];
    }
  }
  if (opts.batch) {
    bool done = result == Arena::MatchPhase::Victory ||
                result == Arena::MatchPhase::Defeat;
    return done ? 0 : 1;
  }
  std::printf("\nresult: %s after %.0fs of game time (round %d)\n",
              phaseName(result), seconds, director.round());
  std::printf("peak enemies alive: %d\n", peakEnemies);
  if (opts.juggernaut) printJuggernauts({out}, opts.trialKind);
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

int main(int argc, char** argv) {
  Options opts;
  unsigned seed = 7;
  int seeds = 0;

  for (int i = 1; i < argc; i++) {
    std::string arg = argv[i];
    auto next = [&]() -> std::string {
      return i + 1 < argc ? argv[++i] : "";
    };
    if (arg == "--bots") opts.botList = next();
    else if (arg == "--map") opts.mapPath = next();
    else if (arg == "--god") opts.god = true;
    else if (arg == "--suits")
      opts.suits = true;
    else if (arg == "--quiet") opts.quiet = true;
    else if (arg == "--matches")
      opts.matches = std::max(1, std::stoi(next()));
    else if (arg == "--minutes") opts.minutes = std::stof(next());
    else if (arg == "--seed") seed = static_cast<unsigned>(std::stoul(next()));
    else if (arg == "--seeds")
      seeds = std::max(1, std::stoi(next()));
    else if (arg == "--expect") opts.expect = next();
    else if (arg == "--juggernaut") opts.juggernaut = true;
    else if (arg == "--behemoth") {
      opts.juggernaut = true;
      opts.trialKind = Arena::EnemyKind::VenoxaridBehemoth;
    } else if (arg == "--channeler") {
      opts.juggernaut = true;
      opts.trialKind = Arena::EnemyKind::VenoxaridChanneler;
    }
    else if (arg == "--idle") opts.idle = next();
  }

  Logger::init();
  spdlog::set_level(spdlog::level::warn);
  ItemRegistry::instance().loadFromCSV("assets/items.csv");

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
    if (runMatch(opts, seed + static_cast<unsigned>(k), stats) != 0) {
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
