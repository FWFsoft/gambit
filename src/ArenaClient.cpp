#include "ArenaClient.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "Effect.h"
#include "HeroTutorial.h"
#include "Logger.h"
#include "Prompts.h"
#include "Text.h"
#include "config/MinaConfig.h"
#include "config/VolgoreConfig.h"
#include "config/WadeConfig.h"

namespace {

constexpr float STALE_ENEMY_MS = 400.0f;  // not in recent updates: despawned
constexpr float ENEMY_DEATH_ANIM_MS = 700.0f;
constexpr float STALE_PLAYER_MS = 1500.0f;
constexpr float SMOOTHING_RATE = 18.0f;  // per second, toward server pos

// 0xAABBGGRR
constexpr uint32_t COLOR_DAMAGE = 0xFFFFFFFF;
constexpr uint32_t COLOR_CRIT = 0xFF40D8FF;
constexpr uint32_t COLOR_DOT = 0xA078D878;     // dimmed
constexpr uint32_t COLOR_GLANCE = 0xFFC0C0C0;  // grey: bounced off armour
constexpr uint32_t COLOR_PLAYER_HURT = 0xFF5050FF;
constexpr uint32_t COLOR_HEAL = 0xFF90FF90;
constexpr uint32_t COLOR_BUFF = 0xFFFFE080;
constexpr uint32_t COLOR_DEBUFF = 0xFFFF90D0;

float lifetimeFor(const GameEventPacket& p) {
  switch (p.kind) {
    case GameEventKind::Slash:
      return 260.0f;
    case GameEventKind::Cone:
      return 280.0f;
    case GameEventKind::Burst:
      return 320.0f;
    case GameEventKind::Ring:
      return p.param == 1 ? std::max(420.0f, p.value2) : 420.0f;
    case GameEventKind::Beam:
      return std::max(80.0f, p.value2);
    case GameEventKind::Lob:
      return std::max(60.0f, p.value2);
    case GameEventKind::TelegraphCircle:
    case GameEventKind::TelegraphCone:
      return std::max(60.0f, p.value2);
    case GameEventKind::DashTrail:
      return 300.0f;
    case GameEventKind::Tether:
      return std::max(80.0f, p.value2);
    case GameEventKind::SpawnPuff:
      return 450.0f;
    default:
      return 300.0f;
  }
}

// How long each of Volgore's moments is drawn (HeroFx::volgoreAir).
float volgoreSeconds(Arena::VolgoreMoment moment) {
  switch (moment) {
    case Arena::VolgoreMoment::Rip:
      return 0.5f;
    case Arena::VolgoreMoment::Drag:
      return (Config::Volgore::DRAG_HAUL_MS + Config::Volgore::DRAG_PULL_MS) /
                 1000.0f +
             0.12f;
    case Arena::VolgoreMoment::Gore:
      return Config::Volgore::GORE_TEAR_MS / 1000.0f + 0.6f;
    case Arena::VolgoreMoment::RedPress:
      return Config::Volgore::PRESS_SLAM_MS / 1000.0f + 1.4f;
    case Arena::VolgoreMoment::RedSave:
      return Config::Volgore::SAVE_BURST_MS / 1000.0f + 1.7f;
    case Arena::VolgoreMoment::RedFilled:
      return 1.2f;
    case Arena::VolgoreMoment::None:
      break;
  }
  return 0.3f;
}

// How long each of Mina's moments is drawn (HeroFx::minaAir).
float minaLifeMs(Arena::MinaMoment moment) {
  using M = Arena::MinaMoment;
  switch (moment) {
  case M::Detonate:
    return Config::Mina::BLAST_LIFE_SECONDS * 1000.0f;
  case M::BigFuse:
    return Config::Mina::BIG_FUSE_MS;
  case M::BigOne:
    return Config::Mina::BIG_LIFE_SECONDS * 1000.0f;
  case M::Hit:
  case M::BigHit:
  case M::Execute:
  case M::Golazo:
    return 1200.0f;
  case M::Head:
  case M::BigHead:
  case M::RecallHit:
    return 200.0f;
  default:
    return 700.0f;
  }
}

}  // namespace

ArenaClient::ArenaClient() {
  EventBus::instance().subscribe<NetworkPacketReceivedEvent>(
      [this](const NetworkPacketReceivedEvent& e) { onPacket(e); });
  EventBus::instance().subscribe<UpdateEvent>(
      [this](const UpdateEvent& e) { onUpdate(e); });
}

const ArenaClient::HelpPing* ArenaClient::helpPingFrom(
    uint32_t playerId) const {
  for (auto it = pings.rbegin(); it != pings.rend(); ++it) {
    if (it->playerId == playerId) return &*it;
  }
  return nullptr;
}

const MatchPlayerState* ArenaClient::matchPlayer(uint32_t playerId) const {
  for (const auto& p : matchState.players) {
    if (p.playerId == playerId) return &p;
  }
  return nullptr;
}

void ArenaClient::onPacket(const NetworkPacketReceivedEvent& e) {
  if (e.size == 0) return;
  // In embedded mode the server shares this EventBus; packets travelling
  // client -> server carry a non-zero client id and are not for us.
  if (e.clientId != 0) return;

  PacketType type = static_cast<PacketType>(e.data[0]);
  switch (type) {
    case PacketType::StateUpdate:
      onStateUpdate(deserializeStateUpdate(e.data, e.size));
      break;
    case PacketType::EnemyStateUpdate:
      onEnemyUpdate(deserializeEnemyStateUpdate(e.data, e.size));
      break;
    case PacketType::EnemyDied: {
      EnemyDiedPacket packet = deserializeEnemyDied(e.data, e.size);
      auto it = enemyViews.find(packet.enemyId);
      if (it != enemyViews.end() && !it->second.dying) {
        it->second.dying = true;
        it->second.deathMs = 0.0f;
      }
      break;
    }
    case PacketType::PlayerLeft: {
      PlayerLeftPacket packet = deserializePlayerLeft(e.data, e.size);
      playerViews.erase(packet.playerId);
      cursors.erase(packet.playerId);
      terminalStates.erase(packet.playerId);
      break;
    }
    case PacketType::LobbyCursor: {
      if (e.size != LOBBY_CURSOR_SIZE) break;
      const LobbyCursorPacket packet = deserializeLobbyCursor(e.data, e.size);
      cursors[packet.playerId] = packet;
      break;
    }
    case PacketType::TerminalState: {
      TerminalStatePacket packet;
      if (!deserialize(e.data, e.size, packet)) break;
      terminalStates[packet.playerId] = packet;
      break;
    }
    case PacketType::TerminalNames: {
      TerminalNamesPacket packet;
      if (deserialize(e.data, e.size, packet)) namesToType = packet;
      break;
    }
    case PacketType::HelpPing: {
      HelpPingPacket packet = deserializeHelpPing(e.data, e.size);
      // A new call from the same player replaces their old one.
      pings.erase(std::remove_if(pings.begin(), pings.end(),
                                 [&](const HelpPing& p) {
                                   return p.playerId == packet.playerId;
                                 }),
                  pings.end());
      HelpPing ping;
      ping.playerId = packet.playerId;
      ping.x = packet.x;
      ping.y = packet.y;
      pings.push_back(ping);
      break;
    }
    case PacketType::CombatLog: {
      const CombatLogPacket packet = deserializeCombatLog(e.data, e.size);
      LogLine line;
      line.kind = packet.kind;
      line.heroId = packet.heroId;
      line.otherId = packet.sourceId;
      line.amount = packet.amount;
      line.healthAfter = packet.healthAfter;
      line.who = packet.who;
      line.what = packet.what;
      addLogLine(line);
      // Damage taken, by what dealt it, for the meters.
      std::string source;
      switch (packet.kind) {
        case CombatLogKind::Hit:
          source = line.what.empty() ? line.who : line.who + ": " + line.what;
          break;
        case CombatLogKind::Dot:
          source = Text::fmt(Text::Id::MeterTakenDot, {{"effect", line.what}});
          break;
        case CombatLogKind::Shared:
          source = Text::cstr(Text::Id::MeterTakenShared);
          break;
        default:
          source = Text::cstr(Text::Id::MeterTakenOther);
          break;
      }
      meterNumbers.addTaken(packet.heroId, source, packet.amount, nowSeconds());
      if (packet.healthAfter <= 0.0f) {
        // The hit that downed them: the recap's headline, and what they
        // still had ready (the last state the server sent).
        line.kind = LOG_DOWN;
        addLogLine(line);
        auto hero = playerViews.find(packet.heroId);
        downCooldowns[packet.heroId] = hero == playerViews.end()
                                           ? std::vector<CooldownAtDown>{}
                                           : longCooldowns(hero->second.state);
      }
      break;
    }
    case PacketType::MeterLedger:
      meterNumbers.setLedger(deserializeMeterLedger(e.data, e.size),
                             nowSeconds());
      break;
    case PacketType::GameEvent:
      eventCount++;
      onGameEvent(deserializeGameEvent(e.data, e.size));
      break;
    case PacketType::MatchState: {
      matchState = deserializeMatchState(e.data, e.size);
      matchReceived = true;
      if (matchState.phase != lastPhase) {
        // Leaving a fight clears whatever was still on screen.
        Arena::MatchPhase phase =
            static_cast<Arena::MatchPhase>(matchState.phase);
        if (phase != Arena::MatchPhase::Round &&
            phase != Arena::MatchPhase::BossFight) {
          shots.clear();
          groundZones.clear();
          fx.clear();
        }
        lastPhase = matchState.phase;
      }
      break;
    }
    default:
      break;
  }
}

void ArenaClient::onStateUpdate(const StateUpdatePacket& packet) {
  for (const PlayerState& state : packet.players) {
    PlayerView& view = playerViews[state.playerId];
    bool teleported = false;
    if (view.hasPosition) {
      float dx = state.x - view.x;
      float dy = state.y - view.y;
      // Blinks and round teleports should not smear across the map.
      teleported = dx * dx + dy * dy > 220.0f * 220.0f;
    }
    // A new global cooldown: moves have their own lengths, so the bar's sweep
    // needs the whole of this one.
    if (state.gcd > view.state.gcd) {
      view.gcdTotalMs = state.gcd * Arena::GCD_STEP_MS;
    }
    view.state = state;
    if (!view.hasPosition || teleported) {
      view.x = state.x;
      view.y = state.y;
      view.hasPosition = true;
    }
    view.lastSeenMs = timeMs;
  }
}

void ArenaClient::onEnemyUpdate(const EnemyStateUpdatePacket& packet) {
  for (const NetworkEnemyState& state : packet.enemies) {
    EnemyView& view = enemyViews[state.id];
    bool wasDead = view.hasPosition &&
                   view.state.state == static_cast<uint8_t>(3);  // Dead
    view.state = state;
    if (!view.hasPosition) {
      view.x = state.x;
      view.y = state.y;
      view.hasPosition = true;
    }
    if (state.state == 3 && !wasDead && !view.dying) {
      view.dying = true;
      view.deathMs = 0.0f;
    }
    if (std::abs(state.vx) > 5.0f) view.faceLeft = state.vx < 0.0f;
    view.lastSeenMs = timeMs;
  }
}

void ArenaClient::pushBanner(const std::string& title,
                             const std::string& subtitle, uint32_t color,
                             float lifeMs) {
  // Only the newest couple of banners matter.
  if (bannerQueue.size() >= 2) bannerQueue.erase(bannerQueue.begin());
  Banner banner;
  banner.title = title;
  banner.subtitle = subtitle;
  banner.color = color;
  banner.lifeMs = lifeMs;
  bannerQueue.push_back(banner);
}

void ArenaClient::meterAdd(uint32_t by, float damage, float healing) {
  if (by == 0) return;
  Meter& m = meters[by];
  if (timeMs - m.lastMs > METER_IDLE_MS) m = Meter{0, 0, timeMs, timeMs};
  m.damage += damage;
  m.healing += healing;
  m.lastMs = timeMs;
}

bool ArenaClient::hasPoiseWord(uint32_t enemyId) const {
  for (const FloatText& t : texts) {
    if (t.poiseRank != 0 && t.poiseOn == enemyId && t.ageMs < t.lifeMs) {
      return true;
    }
  }
  return false;
}

void ArenaClient::showPoiseWord(uint32_t enemyId, uint8_t rank,
                                FloatText word) {
  word.poiseOn = enemyId;
  word.poiseRank = rank;
  for (FloatText& t : texts) {
    if (t.poiseRank == 0 || t.poiseOn != enemyId || t.ageMs >= t.lifeMs) {
      continue;
    }
    if (t.poiseRank < rank) t = word;  // the stronger word replaces it
    return;
  }
  texts.push_back(word);
}

void ArenaClient::onGameEvent(const GameEventPacket& p) {
  VfxTheme theme = static_cast<VfxTheme>(p.param2);
  // An enemy's warning marker: the one-time prompts may want to say so. Only
  // the red ones: heroes mark their own leaps with other colours.
  if ((p.kind == GameEventKind::TelegraphCircle ||
       p.kind == GameEventKind::TelegraphCone) &&
      theme == VfxTheme::Danger) {
    EventBus::instance().publish(
        Prompts::PromptTriggerEvent{Prompts::Trigger::FirstTelegraph});
  }

  switch (p.kind) {
    case GameEventKind::AbilityCast: {
      auto it = playerViews.find(p.sourceId);
      if (it == playerViews.end()) break;
      PlayerView& view = it->second;
      view.castMs = view.castTotalMs = std::max(80.0f, p.value);
      view.castSlot = p.param;
      view.swingHoldMs = p.param == 0 ? p.value2 : 0.0f;
      view.castCount++;
      view.castVariant = static_cast<uint8_t>(p.extraId);
      view.castAlt = view.state.resource >= 200;
      float dx = p.x2 - p.x;
      float dy = p.y2 - p.y;
      float d = std::sqrt(dx * dx + dy * dy);
      if (d > 0.001f) {
        view.castDirX = dx / d;
        view.castDirY = dy / d;
      }
      break;
    }

    case GameEventKind::PlayMade: {
      // A Playmaker's play (#120). Plays are common (about one every 17 s
      // in ArenaSim), so everyone sees it where it happened; the banner is
      // for its maker, and for the crew only when it was big.
      const bool mine = p.sourceId == localPlayerId;
      const bool big = p.param2 >= 3 || p.param >= 6;
      if (mine || big) {
        const Arena::KitInfo* kit = Arena::kitInfo(p.extraId);
        std::string line = Text::fmt(
            Text::Id::BannerPlayMadeSub,
            {{"name", kit ? kit->name
                          : Arena::archetypeName(Arena::Archetype::Playmaker)},
             {"caught", static_cast<int>(p.param)},
             {"kills", static_cast<int>(p.param2)},
             {"damage", Text::num(p.value, 0)}});
        pushBanner(Text::get(Text::Id::BannerPlayMadeTitle), line, 0xFF60D8FF,
                   2600.0f);
      }
      // No second copy in the world: the banner carries it (#words).
      break;
    }

    case GameEventKind::RoleMoment: {
      // Each role's best moment, for everyone: they are rare (an opening
      // burst and a clean pull at most once a fight, saves seldom), and
      // seeing a crewmate's is the point ("when I win, we win").
      auto nameOf = [&](uint32_t id) -> std::string {
        auto it = playerViews.find(id);
        const Arena::KitInfo* kit =
            it != playerViews.end()
                ? Arena::kitInfo(it->second.state.characterId)
                : nullptr;
        return kit ? kit->name : "";
      };
      Text::Id title = Text::Id::BannerRoleBurstTitle,
               sub = Text::Id::BannerRoleBurstSub;
      uint32_t colour = 0xFF4A6CFF;  // the Striker's warm red-orange (ABGR)
      if (p.param == RoleMoment::Save) {
        title = Text::Id::BannerRoleSaveTitle;
        sub = Text::Id::BannerRoleSaveSub;
        colour = 0xFFA8F070;  // the heal's mint
      } else if (p.param == RoleMoment::Pull) {
        title = Text::Id::BannerRolePullTitle;
        sub = Text::Id::BannerRolePullSub;
        colour = 0xFFF0D8B0;  // steel blue
      } else if (p.param != RoleMoment::Burst) {
        break;
      }
      std::string line;
      if (p.param == RoleMoment::Burst) {
        line = Text::fmt(sub, {{"name", nameOf(p.sourceId)},
                               {"damage", Text::num(p.value, 0)}});
      } else if (p.param == RoleMoment::Save) {
        line = Text::fmt(
            sub, {{"name", nameOf(p.sourceId)}, {"ally", nameOf(p.extraId)}});
      } else {
        line = Text::fmt(sub, {{"name", nameOf(p.sourceId)},
                               {"count", static_cast<int>(p.value)},
                               {"seconds", Text::num(p.value2, 1)}});
      }
      pushBanner(Text::get(title), line, colour, 2200.0f);
      break;
    }

    case GameEventKind::AttackCancelled: {
      // The swing was cancelled before its hit: cut the animation short.
      auto it = playerViews.find(p.sourceId);
      if (it != playerViews.end() && it->second.castSlot == 0) {
        it->second.castMs = 0.0f;
        it->second.swingHoldMs = 0.0f;
      }
      break;
    }

    case GameEventKind::Reveal: {
      reveals.push_back({p.x, p.y, p.value});
      pushBanner(Text::get(Text::Id::BannerProbeTitle),
                 Text::get(Text::Id::BannerProbeSub), 0xFFFFD080, 3000.0f);
      break;
    }

    case GameEventKind::HitStop: {
      auto attacker = playerViews.find(p.sourceId);
      if (attacker != playerViews.end()) {
        attacker->second.hitStopMs =
            std::max(attacker->second.hitStopMs, p.value);
      }
      auto target = enemyViews.find(p.extraId);
      if (target != enemyViews.end()) {
        EnemyView& held = target->second;
        held.hitStopMs = std::max(held.hitStopMs, p.value2);
        held.heldUnhurt = p.param == 1;
        // Lit up for the whole hold, then the usual short flash.
        if (!held.heldUnhurt) {
          held.hitFlashMs = std::max(held.hitFlashMs, p.value2 + 80.0f);
        }
      }
      break;
    }

    case GameEventKind::EnemyAttack: {
      auto it = enemyViews.find(p.sourceId);
      if (it == enemyViews.end()) break;
      EnemyView& view = it->second;
      view.attackMs = view.attackTotalMs = std::max(60.0f, p.value);
      view.aimX = p.x2;
      view.aimY = p.y2;
      if (std::abs(p.x2 - p.x) > 2.0f) view.faceLeft = p.x2 < p.x;
      break;
    }

    case GameEventKind::ProjectileSpawn: {
      // A spawn for a shot we already have is its new course (it struck one
      // of Kade's mirrors).
      bool turned = false;
      for (Projectile& known : shots) {
        if (known.id != p.extraId) continue;
        known.x = p.x;
        known.y = p.y;
        known.vx = p.x2;
        known.vy = p.y2;
        known.lifeMs = known.ageMs + p.value2;
        turned = true;
      }
      if (turned) break;
      Projectile shot;
      shot.id = p.extraId;
      shot.x = p.x;
      shot.y = p.y;
      shot.vx = p.x2;
      shot.vy = p.y2;
      shot.radius = p.value;
      shot.lifeMs = p.value2;
      shot.theme = theme;
      shot.sprite = p.param;
      shot.fromEnemy = p.sourceIsEnemy;
      shots.push_back(shot);
      break;
    }

    case GameEventKind::ProjectileEnd: {
      for (size_t i = 0; i < shots.size(); i++) {
        if (shots[i].id != p.extraId) continue;
        // A small pop where it ended.
        Fx pop;
        pop.kind = GameEventKind::Burst;
        pop.x = p.x;
        pop.y = p.y;
        pop.x2 = pop.y2 = 0;
        pop.value = shots[i].radius * 1.8f;
        pop.value2 = 0;
        pop.param = 1;  // lifted to projectile height
        pop.theme = shots[i].theme;
        pop.lifeMs = 180.0f;
        fx.push_back(pop);
        shots.erase(shots.begin() + i);
        break;
      }
      break;
    }

    case GameEventKind::ZoneSpawn: {
      Zone zone;
      zone.id = p.extraId;
      zone.x = p.x;
      zone.y = p.y;
      zone.radius = p.value;
      zone.lifeMs = p.value2;
      zone.theme = theme;
      zone.variant = p.param;
      zone.fromEnemy = p.sourceIsEnemy;
      zone.ownerId = p.sourceId;
      zone.dirX = p.x2;
      zone.dirY = p.y2;
      groundZones.push_back(zone);
      break;
    }

    case GameEventKind::ZoneEnd: {
      groundZones.erase(
          std::remove_if(groundZones.begin(), groundZones.end(),
                         [&](const Zone& z) { return z.id == p.extraId; }),
          groundZones.end());
      break;
    }

    case GameEventKind::Damage: {
      bool onPlayer = (p.param & 2) != 0;
      bool crit = (p.param & 1) != 0;
      bool dot = (p.param & 4) != 0;
      bool glanced = (p.param & 8) != 0;
      bool immune = (p.param & 16) != 0;  // a Diver (issue #107)
      if (immune) {
        FloatText text;
        float jitter = static_cast<float>((eventCount * 37) % 41) - 20.0f;
        text.x = p.x + jitter;
        text.y = p.y - 46.0f;
        text.driftX = jitter * 0.6f;
        text.text = "IMMUNE";
        text.color = COLOR_GLANCE;
        text.size = 13.0f;
        text.lifeMs = 550.0f;
        texts.push_back(text);
        break;
      }
      if (p.sourceIsEnemy) {
        auto it = enemyViews.find(p.sourceId);
        if (it != enemyViews.end()) {
          it->second.hitFlashMs = 120.0f;
          it->second.hitMs = 0.0f;
        }
      } else {
        auto it = playerViews.find(p.sourceId);
        if (it != playerViews.end()) {
          PlayerView& hurt = it->second;
          hurt.hitFlashMs = 160.0f;
          if (!dot) hurt.hitMs = 0.0f;
          hurt.rollTaken += p.value;
          hurt.rollTakenQuietMs = 0.0f;
          if (!dot && hurt.state.maxHealth > 0.0f &&
              p.value >= hurt.state.maxHealth * BIG_HIT_FRACTION) {
            hurt.bigHitMs = 0.0f;
          }
        }
      }
      if (p.value < 0.5f) break;
      if (!dot) {
        // Impact flash on whatever got hit: every hit should feel like one.
        Fx spark;
        spark.kind = GameEventKind::HitSpark;
        spark.x = p.x;
        spark.y = p.y;
        spark.x2 = static_cast<float>((eventCount * 53) % 628) / 100.0f;
        spark.y2 = 0;
        spark.value = crit ? 30.0f : (p.value >= 30.0f ? 24.0f : 17.0f);
        spark.value2 = 0;
        spark.param = onPlayer ? 1 : 0;
        spark.theme = onPlayer ? VfxTheme::Blood
                               : (crit ? VfxTheme::Holy : VfxTheme::Neutral);
        spark.lifeMs = 170.0f;
        // Wade's lands with his fist and throws sweat (HeroFx::punchImpact), so
        // it lasts longer and holds with him.
        auto by = onPlayer ? playerViews.end() : playerViews.find(p.extraId);
        bool drawn = false;
        if (by != playerViews.end() &&
            by->second.state.characterId == Arena::CharacterId::Wade) {
          spark.ownerId = p.extraId;
          spark.lifeMs = 1100.0f;
          // The Power Shot pops its target up, unless that is a boss or is
          // showing an attack of its own.
          auto hurt = enemyViews.find(p.sourceId);
          if (by->second.castVariant == Arena::WadeForm::Uppercut &&
              p.value >= Config::Wade::POWER_HOP_MIN_DAMAGE &&
              hurt != enemyViews.end() && hurt->second.attackMs <= 0.0f &&
              Arena::enemyDef(
                  static_cast<Arena::EnemyKind>(hurt->second.state.type))
                      .tier != Arena::EnemyTier::Boss) {
            hurt->second.hopMs = Config::Wade::POWER_HOP_MS;
          }
          // A Liver Shot's second beat belongs to the spark of its first,
          // which has stood still with him since.
          drawn = by->second.castVariant == Arena::WadeForm::LiverShot &&
                  std::any_of(fx.begin(), fx.end(), [&](const Fx& f) {
                    return f.kind == GameEventKind::HitSpark &&
                           f.ownerId == p.extraId && f.ageMs < 120.0f;
                  });
        }
        if (!drawn) fx.push_back(spark);
      }
      FloatText text;
      // Scatter numbers a little so stacked hits stay readable.
      float jitter = static_cast<float>((eventCount * 37) % 41) - 20.0f;
      text.x = p.x + jitter;
      text.y = p.y - (onPlayer ? 70.0f : 46.0f);
      text.driftX = jitter * 0.6f;
      char buffer[24];
      std::snprintf(buffer, sizeof(buffer), crit ? "%.0f!" : "%.0f", p.value);
      text.text = buffer;
      if (!onPlayer) meterAdd(p.extraId, p.value, 0.0f);
      text.lane = onPlayer ? 2 : 1;
      text.by = p.extraId;
      text.on = p.sourceId;
      text.lifeMs = 1300.0f;
      if (onPlayer) {
        text.color = COLOR_PLAYER_HURT;
        text.size = 17.0f;
      } else if (crit) {
        text.color = COLOR_CRIT;
        text.size = 24.0f;
        text.lifeMs = 1500.0f;
      } else if (glanced) {
        // Bounced off the Juggernaut's hide: small and grey, so the crew
        // reads "this isn't working" and looks for the Striker or a stun.
        text.color = COLOR_GLANCE;
        text.size = 14.0f;
      } else if (dot) {
        // Ticks are the background hum of a build: keep them quiet so the
        // big moments (detonations, crits) stand out.
        text.color = COLOR_DOT;
        text.size = 12.0f;
      } else {
        text.color = COLOR_DAMAGE;
        text.size = p.value >= 40.0f ? 20.0f : 16.0f;
      }
      texts.push_back(text);
      break;
    }

    case GameEventKind::Heal: {
      auto healed = playerViews.find(p.sourceId);
      if (healed != playerViews.end() && !p.sourceIsEnemy) {
        LogLine line;
        line.kind = LOG_HEAL;
        line.heroId = p.sourceId;
        line.otherId = p.extraId;
        line.amount = p.value;
        addLogLine(line);
      }
      if (healed != playerViews.end()) {
        healed->second.rollHealed += p.value;
        healed->second.rollHealedQuietMs = 0.0f;
        if (p.param & 1) healed->second.echoMs = 0.0f;
      }
      FloatText text;
      text.x = p.x;
      text.y = p.y - 78.0f;
      char buffer[24];
      std::snprintf(buffer, sizeof(buffer), "+%.0f", p.value);
      text.text = buffer;
      text.color = COLOR_HEAL;
      text.size = 16.0f;
      meterAdd(p.extraId, 0.0f, p.value);
      text.lane = 1;  // a heal you did
      text.by = p.extraId;
      text.on = p.sourceId;
      text.lifeMs = 1300.0f;
      texts.push_back(text);
      break;
    }

    case GameEventKind::PoiseBreak: {
      if (p.param == 2) {
        // Shatter: broken again while Off Balance. Its own word, a bigger
        // burst, never merged into "BREAK xN": the Striker's cue.
        FloatText text;
        text.x = p.x;
        text.y = p.y - 120.0f;
        text.text = "SHATTER";
        text.color = 0xFFFFE070;  // bright cyan-white
        text.size = 26.0f;
        text.lifeMs = 1300.0f;
        showPoiseWord(p.sourceId, 3, text);
        GameEventPacket burst;
        burst.kind = GameEventKind::Burst;
        burst.x = p.x;
        burst.y = p.y;
        burst.value = Arena::Tuning::SHATTER_RADIUS;
        burst.param2 = static_cast<uint8_t>(VfxTheme::Ice);
        onGameEvent(burst);
        break;
      }
      // A poise break (ZEPHYR_KIT.md): everyone sees it where it happened,
      // with its own word, so the crew knows to hit it now.
      // A mass break (a Storm Cell erupting) would stack a pile of words:
      // breaks close together in time and place become one "BREAK xN".
      bool merged = false;
      // One word at a time per enemy, the strongest wins (BREAK < STAGGERED
      // < SHATTER): the break and its shatter fire together and used to
      // draw on top of each other.
      const int rank = p.param == 1 ? 2 : 1;
      FloatText word;
      word.x = p.x;
      word.y = p.y - 96.0f;
      word.text = p.param == 1 ? "STAGGERED" : "BREAK";
      word.color = 0xFFFFF0A0;  // pale cyan-white
      word.size = p.param == 1 ? 24.0f : 20.0f;
      word.lifeMs = 1100.0f;
      if (hasPoiseWord(p.sourceId)) {
        showPoiseWord(p.sourceId, rank, word);
        merged = true;  // burst only
      }
      for (FloatText& t : texts) {
        if (merged) break;
        if (t.text.rfind("BREAK", 0) != 0 || t.ageMs > 400.0f) continue;
        if (std::fabs(t.x - p.x) > 320.0f ||
            std::fabs(t.y + 96.0f - p.y) > 240.0f) {
          continue;
        }
        int n = 1;
        if (t.text.size() > 7) n = std::atoi(t.text.c_str() + 7);
        char word[24];
        std::snprintf(word, sizeof(word), "BREAK x%d", n + 1);
        t.text = word;
        t.size = std::min(30.0f, t.size + 2.0f);
        t.ageMs = 0.0f;
        t.lifeMs = 1500.0f;
        merged = true;
        break;
      }
      GameEventPacket burst;
      burst.kind = GameEventKind::Burst;
      burst.x = p.x;
      burst.y = p.y;
      burst.value = 52.0f;
      burst.param2 = static_cast<uint8_t>(VfxTheme::Ice);
      if (merged) {
        onGameEvent(burst);
        break;
      }
      showPoiseWord(p.sourceId, rank, word);
      onGameEvent(burst);
      break;
    }

    case GameEventKind::CannotCast: {
      FloatText text;
      text.x = p.x;
      text.y = p.y - 78.0f;
      text.text = Text::get(Text::Id::FloatCantCast);
      text.color = COLOR_DEBUFF;
      text.size = 15.0f;
      text.lifeMs = 1000.0f;
      texts.push_back(text);
      break;
    }

    case GameEventKind::EffectText:
      // No effect names in the world: the unit-frame icons name them.
      break;

    case GameEventKind::ShieldBubble: {
      auto it = playerViews.find(p.sourceId);
      if (it != playerViews.end()) {
        it->second.shieldBubbleMs = std::min(p.value2, 60000.0f);
        it->second.shieldTheme = p.param2;
      }
      break;
    }

    case GameEventKind::Announcement: {
      switch (static_cast<Announcement>(p.param)) {
        case Announcement::RoundStart:
          pushBanner(Text::get(Text::Id::BannerDaybreakTitle),
                     Text::get(Text::Id::BannerDaybreakSub), 0xFFFFE0A0);
          break;
        case Announcement::ZoneShrinking:
          pushBanner(Text::get(Text::Id::BannerZoneClosingTitle),
                     Text::get(Text::Id::BannerZoneClosingSub), 0xFFFFB060);
          break;
        case Announcement::ReturnToShip:
          pushBanner(Text::get(Text::Id::BannerNightfallTitle),
                     Text::get(Text::Id::BannerNightfallSub), 0xFF60C0FF);
          break;
        case Announcement::ShipUnderAttack:
          pushBanner(Text::get(Text::Id::BannerShipAttackedTitle), "",
                     0xFF5060FF, 2200.0f);
          break;
        case Announcement::ShipTurretsOnline:
          break;  // retired
        case Announcement::ShipUpgraded:
          pushBanner(Text::get(Text::Id::BannerShipUpgradedTitle),
                     Text::get(Text::Id::BannerShipUpgradedSub), 0xFF90FF90,
                     4000.0f);
          break;
        // Enemy questions (F6, #119): name it, and say how to answer it.
        case Announcement::QuestionBehemoth:
          pushBanner(Text::get(Text::Id::BannerBehemothTitle),
                     Text::get(Text::Id::BannerBehemothSub), 0xFFFF9E61,
                     3200.0f);
          break;
        case Announcement::QuestionChanneler:
          pushBanner(Text::get(Text::Id::BannerChannelerTitle),
                     Text::get(Text::Id::BannerChannelerSub), 0xFF70D8FF,
                     3200.0f);
          break;
        case Announcement::QuestionDiver:
          pushBanner(Text::get(Text::Id::BannerDiverTitle),
                     Text::get(Text::Id::BannerDiverSub), 0xFFFF80C8, 3200.0f);
          break;
        case Announcement::QuestionWarden:
          pushBanner(Text::get(Text::Id::BannerWardenTitle),
                     Text::get(Text::Id::BannerWardenSub), 0xFFA0F0B0, 3200.0f);
          break;
        case Announcement::QuestionJuggernaut:
          pushBanner(Text::get(Text::Id::BannerJuggernautTitle),
                     Text::get(Text::Id::BannerJuggernautSub), 0xFF5A6CFF,
                     3200.0f);
          break;
        case Announcement::QuestionBruiser:
          pushBanner(Text::get(Text::Id::BannerBruiserTitle),
                     Text::get(Text::Id::BannerBruiserSub), 0xFF5050E0,
                     3200.0f);
          break;
        case Announcement::QuestionHexTotem:
          pushBanner(Text::get(Text::Id::BannerHexTotemTitle),
                     Text::get(Text::Id::BannerHexTotemSub), 0xFFE070B8,
                     3200.0f);
          break;
        case Announcement::QuestionBurner:
          pushBanner(Text::get(Text::Id::BannerBurnerTitle),
                     Text::get(Text::Id::BannerBurnerSub), 0xFF3A8CFF, 3200.0f);
          break;
        case Announcement::RoofTurretOnline:
          pushBanner(Text::get(Text::Id::BannerRoofTurretTitle),
                     Text::get(Text::Id::BannerRoofTurretSub), 0xFF90FF90);
          break;
        case Announcement::Intermission:
          pushBanner(Text::get(Text::Id::BannerNightTitle),
                     Text::get(Text::Id::BannerNightSub), 0xFFFFE0A0);
          break;
        case Announcement::BossIncoming:
          pushBanner(Text::get(Text::Id::BannerBossTitle),
                     Text::get(Text::Id::BannerBossSub), 0xFF6060FF, 4500.0f);
          break;
        case Announcement::Victory:
          pushBanner(Text::get(Text::Id::BannerVictoryTitle), "", 0xFF90FF90,
                     6000.0f);
          break;
        case Announcement::Defeat:
          pushBanner(Text::get(Text::Id::BannerDefeatTitle), "", 0xFF5060FF,
                     6000.0f);
          break;
        case Announcement::PlayerDown:
          pushBanner(Text::get(Text::Id::BannerPlayerDownTitle),
                     Text::get(Text::Id::BannerPlayerDownSub), 0xFF5060FF,
                     2200.0f);
          break;
        case Announcement::PlayerRevived:
          pushBanner(Text::get(Text::Id::BannerRevivedTitle), "", 0xFF90FF90,
                     1600.0f);
          break;
        case Announcement::ScrapDelivered:
          pushBanner(Text::get(Text::Id::BannerScrapDeliveredTitle),
                     Text::get(Text::Id::BannerScrapDeliveredSub), 0xFFFFE0A0,
                     2200.0f);
          break;
        case Announcement::ScrapSalvaged:
          pushBanner(Text::get(Text::Id::BannerScrapSalvagedTitle),
                     Text::get(Text::Id::BannerScrapSalvagedSub), 0xFF6EBEFF,
                     2200.0f);
          break;
        case Announcement::ObjectiveComplete:
          pushBanner(Text::get(Text::Id::BannerObjectiveCompleteTitle), "",
                     0xFF90FF90, 2000.0f);
          break;
      }
      break;
    }

    default: {
      // Everything else is a simple timed visual.
      Fx effect;
      effect.kind = p.kind;
      effect.x = p.x;
      effect.y = p.y;
      effect.x2 = p.x2;
      effect.y2 = p.y2;
      effect.value = p.value;
      effect.value2 = p.value2;
      effect.param = p.param;
      effect.theme = theme;
      effect.lifeMs = lifetimeFor(p);
      if (p.kind == GameEventKind::Slash) effect.ownerId = p.sourceId;
      // Wade's own effects are drawn by HeroFx, on his clock.
      if (auto by = playerViews.find(p.sourceId);
          !p.sourceIsEnemy && by != playerViews.end() &&
          by->second.state.characterId == Arena::CharacterId::Wade) {
        effect.ownerId = p.sourceId;
        const bool shape = p.kind == GameEventKind::Ring ||
                           p.kind == GameEventKind::Burst ||
                           p.kind == GameEventKind::Cone ||
                           p.kind == GameEventKind::TelegraphCone;
        if (shape) effect.moment = static_cast<uint8_t>(p.extraId);
        if (effect.moment != 0) effect.lifeMs = 1200.0f;
      }
      // Mina's say what they are. They run on their own clock: her ball is
      // away from her, so what stops her does not stop them.
      if (auto by = playerViews.find(p.sourceId);
          p.kind == GameEventKind::Burst && !p.sourceIsEnemy &&
          p.extraId != 0 && by != playerViews.end() &&
          by->second.state.characterId == Arena::CharacterId::Mina) {
        effect.mina = static_cast<Arena::MinaMoment>(p.extraId);
        if (effect.mina == Arena::MinaMoment::Primed) {
          by->second.primedId = static_cast<uint32_t>(p.value2);
          by->second.primedMs = p.value;
          by->second.primedRadius = p.x2;
          break; // a state, drawn on her bombs and on the enemy
        }
        effect.minaId = p.sourceId;
        effect.lifeMs = minaLifeMs(effect.mina);
      }
      // Volgore's hold with him, like his swings.
      if (auto by = playerViews.find(p.sourceId);
          (p.kind == GameEventKind::Burst || p.kind == GameEventKind::Cone) &&
          !p.sourceIsEnemy && p.extraId != 0 && by != playerViews.end() &&
          by->second.state.characterId == Arena::CharacterId::Volgore) {
        effect.volgore = static_cast<Arena::VolgoreMoment>(p.extraId);
        effect.ownerId = p.sourceId;
        effect.lifeMs = volgoreSeconds(effect.volgore) * 1000.0f;
      }
      fx.push_back(effect);
      break;
    }
  }
}

void ArenaClient::onUpdate(const UpdateEvent& e) {
  // A hero's tutorial holds the fight still, and so everything drawn of it.
  float dtMs = HeroTutorial::frozen() ? 0.0f : e.deltaTime;
  float dt = dtMs / 1000.0f;
  timeMs += dtMs;
  float blend = std::min(1.0f, dt * SMOOTHING_RATE);

  for (auto it = playerViews.begin(); it != playerViews.end();) {
    PlayerView& view = it->second;
    if (timeMs - view.lastSeenMs > STALE_PLAYER_MS) {
      it = playerViews.erase(it);
      continue;
    }
    view.primedMs = std::max(0.0f, view.primedMs - dtMs);
    view.x += (view.state.x - view.x) * blend;
    view.y += (view.state.y - view.y) * blend;
    // Hitstop: the attack clip and its cast timer hold for the beat.
    float heldMs = std::min(view.hitStopMs, dtMs);
    view.hitStopMs -= heldMs;
    view.actionSeconds += (dtMs - heldMs) / 1000.0f;
    view.castMs = std::max(0.0f, view.castMs - (dtMs - heldMs));
    view.swingHoldMs = std::max(0.0f, view.swingHoldMs - dtMs);
    view.hitMs += dtMs;
    if (view.state.health <= 0.0f) {
      view.deadMs += dtMs;
    } else {
      view.deadMs = 0.0f;
    }
    view.hitFlashMs = std::max(0.0f, view.hitFlashMs - dtMs);
    view.shieldBubbleMs = std::max(0.0f, view.shieldBubbleMs - dtMs);
    if (view.state.shield <= 0.0f && view.shieldTheme == 0) {
      view.shieldBubbleMs = 0.0f;  // ordinary shields pop when spent
    }
    view.animTime += dt;
    // Rolling counters: count up toward the total (fast enough that a
    // single hit lands within ~0.2 s), and clear once faded out.
    auto roll = [&](float& total, float& shown, float& quiet) {
      quiet += dtMs;
      if (quiet > ROLL_QUIET_MS + ROLL_FADE_MS) {
        total = shown = 0.0f;
        return;
      }
      float step = std::max(40.0f, (total - shown) * 9.0f) * dt;
      shown = std::min(total, shown + step);
    };
    roll(view.rollTaken, view.rollTakenShown, view.rollTakenQuietMs);
    roll(view.rollHealed, view.rollHealedShown, view.rollHealedQuietMs);
    view.bigHitMs += dtMs;
    view.echoMs += dtMs;
    ++it;
  }

  for (auto& ping : pings) ping.ageMs += dtMs;
  pings.erase(std::remove_if(pings.begin(), pings.end(),
                             [](const HelpPing& p) {
                               return p.ageMs >= HELP_PING_LIFE_MS;
                             }),
              pings.end());

  for (auto it = enemyViews.begin(); it != enemyViews.end();) {
    EnemyView& view = it->second;
    bool stale = timeMs - view.lastSeenMs > STALE_ENEMY_MS;
    if (view.dying) {
      view.deathMs += dtMs;
      if (view.deathMs > ENEMY_DEATH_ANIM_MS && stale) {
        it = enemyViews.erase(it);
        continue;
      }
      // Safety net: never keep a corpse around for long.
      if (view.deathMs > 2500.0f) {
        it = enemyViews.erase(it);
        continue;
      }
    } else if (stale) {
      it = enemyViews.erase(it);
      continue;
    }
    view.x += (view.state.x - view.x) * blend;
    view.y += (view.state.y - view.y) * blend;
    if (view.hitStopMs > 0.0f) {
      // Held by a hit: the pose, the windup and the flinch all freeze.
      view.hitStopMs = std::max(0.0f, view.hitStopMs - dtMs);
      view.hitFlashMs = std::max(0.0f, view.hitFlashMs - dtMs);
      view.strikeMs = std::max(0.0f, view.strikeMs - dtMs);
      ++it;
      continue;
    }
    if (view.attackMs > 0.0f) {
      view.attackMs -= dtMs;
      if (view.attackMs <= 0.0f) {
        view.attackMs = 0.0f;
        view.strikeMs = 160.0f;
      }
    }
    view.strikeMs = std::max(0.0f, view.strikeMs - dtMs);
    view.hitFlashMs = std::max(0.0f, view.hitFlashMs - dtMs);
    view.hitMs += dtMs;
    view.animTime += dt;
    // Knocked up: rise fast, drop a little slower.
    view.hopMs = std::max(0.0f, view.hopMs - dtMs);
    if ((view.state.flags & EnemyFlags::Airborne) != 0 || view.hopMs > 0.0f) {
      view.air = std::min(1.0f, view.air + dtMs / 110.0f);
    } else {
      view.air = std::max(0.0f, view.air - dtMs / 140.0f);
    }
    ++it;
  }

  for (auto& effect : fx) {
    // A swing's trail holds while its swinger is held by a hit.
    // Slipping a blow is drawn during the stop it causes, so that one runs on.
    if (effect.ownerId != 0 &&
        effect.moment != static_cast<uint8_t>(Arena::WadeMoment::Slipped)) {
      auto owner = playerViews.find(effect.ownerId);
      if (owner != playerViews.end() && owner->second.hitStopMs > 0.0f) {
        continue;
      }
    }
    effect.ageMs += dtMs;
  }
  fx.erase(std::remove_if(fx.begin(), fx.end(),
                          [](const Fx& f) { return f.ageMs >= f.lifeMs; }),
           fx.end());

  for (auto& shot : shots) {
    shot.ageMs += dtMs;
    shot.x += shot.vx * dt;
    shot.y += shot.vy * dt;
  }
  // The server normally ends projectiles; the grace period covers a lost
  // packet so nothing flies forever.
  shots.erase(std::remove_if(shots.begin(), shots.end(),
                             [](const Projectile& s) {
                               return s.ageMs >= s.lifeMs + 250.0f;
                             }),
              shots.end());

  for (auto& zone : groundZones) zone.ageMs += dtMs;
  groundZones.erase(std::remove_if(groundZones.begin(), groundZones.end(),
                                   [](const Zone& z) {
                                     return z.ageMs >= z.lifeMs + 250.0f;
                                   }),
                    groundZones.end());

  for (auto& text : texts) text.ageMs += dtMs;
  texts.erase(
      std::remove_if(texts.begin(), texts.end(),
                     [](const FloatText& t) { return t.ageMs >= t.lifeMs; }),
      texts.end());
  if (texts.size() > 160) texts.erase(texts.begin(), texts.end() - 160);

  for (auto& banner : bannerQueue) banner.ageMs += dtMs;
  bannerQueue.erase(
      std::remove_if(bannerQueue.begin(), bannerQueue.end(),
                     [](const Banner& b) { return b.ageMs >= b.lifeMs; }),
      bannerQueue.end());
}

void ArenaClient::addLogLine(LogLine line) {
  line.atMs = timeMs;
  logLines.push_back(std::move(line));
  while (logLines.size() > LOG_MAX) logLines.pop_front();
}

std::vector<ArenaClient::CooldownAtDown> ArenaClient::longCooldowns(
    const PlayerState& state) {
  std::vector<CooldownAtDown> out;
  const Arena::KitInfo* kit = Arena::kitInfo(state.characterId);
  if (!kit) return out;
  for (int slot = 0; slot < Arena::SLOT_COUNT; slot++) {
    const Arena::AbilityInfo* ability = Arena::slotAbility(*kit, slot);
    if (slot == 0 || !ability || ability->cooldownMs < RECAP_COOLDOWN_MS)
      continue;
    out.push_back({ability->name, state.cooldowns[slot] * 10.0f});
  }
  std::stable_sort(out.begin(), out.end(),
                   [](const CooldownAtDown& a, const CooldownAtDown& b) {
                     return a.leftMs < b.leftMs;
                   });
  return out;
}

std::vector<ArenaClient::CooldownAtDown> ArenaClient::cooldownsAtDown(
    uint32_t heroId) const {
  auto it = downCooldowns.find(heroId);
  return it == downCooldowns.end() ? std::vector<CooldownAtDown>{} : it->second;
}

std::string ArenaClient::recapSource(const LogLine& line) {
  if (!line.who.empty() && !line.what.empty())
    return line.who + ": " + line.what;
  if (!line.who.empty()) return line.who;
  if (!line.what.empty()) return line.what;
  return Text::cstr(line.kind == CombatLogKind::Shared ? Text::Id::LogShared
                                                       : Text::Id::LogOther);
}

ArenaClient::Recap ArenaClient::recapOf(uint32_t heroId) const {
  Recap r;
  auto down =
      std::find_if(logLines.rbegin(), logLines.rend(), [&](const LogLine& l) {
        return l.kind == LOG_DOWN && l.heroId == heroId;
      });
  if (down == logLines.rend()) return r;
  r.down = true;
  r.killingBlow = recapSource(*down);
  r.killingAmount = down->amount;
  r.cooldowns = cooldownsAtDown(heroId);
  float maxHealth = 0.0f;
  if (auto hero = playerViews.find(heroId); hero != playerViews.end()) {
    maxHealth = hero->second.state.maxHealth;
  }
  // Damage by source and the biggest hit, over the last 5 s.
  const std::vector<LogLine> hits = deathRecap(heroId, RECAP_WINDOW_MS);
  std::vector<const LogLine*> taken;
  for (const LogLine& l : hits) {
    if (l.kind == LOG_HEAL) continue;
    taken.push_back(&l);
    const std::string from = recapSource(l);
    auto it = std::find_if(r.sources.begin(), r.sources.end(),
                           [&](const auto& kv) { return kv.first == from; });
    if (it == r.sources.end()) {
      r.sources.emplace_back(from, l.amount);
    } else {
      it->second += l.amount;
    }
    if (l.amount > r.biggest) {
      r.biggest = l.amount;
      r.biggestFrom = from;
    }
  }
  std::stable_sort(
      r.sources.begin(), r.sources.end(),
      [](const auto& a, const auto& b) { return a.second > b.second; });
  // Health 5 s .. 0 s before: what each hit left (the log's own numbers);
  // before the first hit in the window, what that hit found.
  for (int k = 0; k < 5; k++) {
    const float at = down->atMs - (5 - k) * 1000.0f;
    float health = -1.0f;
    for (const LogLine* l : taken) {
      if (l->atMs <= at && l->healthAfter >= 0.0f) health = l->healthAfter;
    }
    if (health < 0.0f) {
      health = taken.empty() ? maxHealth
                             : std::max(0.0f, taken.front()->healthAfter) +
                                   taken.front()->amount;
    }
    r.hpTrail[k] =
        maxHealth > 0.0f ? std::clamp(health / maxHealth, 0.0f, 1.0f) : 0.0f;
  }
  r.hpTrail[5] = 0.0f;
  return r;
}

std::vector<ArenaClient::LogLine> ArenaClient::deathRecap(
    uint32_t heroId, float windowMs) const {
  std::vector<LogLine> out;
  auto down =
      std::find_if(logLines.rbegin(), logLines.rend(), [&](const LogLine& l) {
        return l.kind == LOG_DOWN && l.heroId == heroId;
      });
  if (down == logLines.rend()) return out;
  const float until = down->atMs;
  for (const LogLine& l : logLines) {
    if (l.heroId != heroId || l.kind == LOG_DOWN) continue;
    if (l.atMs < until - windowMs || l.atMs > until) continue;
    out.push_back(l);
  }
  return out;
}
