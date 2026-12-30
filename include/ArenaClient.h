#pragma once

#include <algorithm>
#include <cstdint>
#include <deque>
#include <string>
#include <unordered_map>
#include <vector>

#include "ArenaData.h"
#include "EventBus.h"
#include "MeterBook.h"
#include "NetworkProtocol.h"

// Client-side picture of the match, built purely from server packets.
// No rendering and no GL here: ArenaView draws what this class tracks, and
// a headless client can read it just as well.
//
// The server resolves all combat and reports what happened as GameEvents;
// this class turns those into short-lived visual objects (slashes, bursts,
// projectiles, floating numbers) and keeps smoothed positions for players
// and enemies.
class ArenaClient {
 public:
  // Scans waiting to be marked on the fog (a probe came online): x, y,
  // radius. The view takes them.
  struct Reveal {
    float x, y, radius;
  };
  std::vector<Reveal> takeReveals() {
    std::vector<Reveal> out;
    out.swap(reveals);
    return out;
  }
  // A banner across the top of the screen (color is IM_COL32).
  void pushBanner(const std::string& title, const std::string& subtitle,
                  uint32_t color, float lifeMs = 3200.0f);
  ArenaClient();

  struct PlayerView {
    PlayerState state;   // latest from the server
    float x = 0, y = 0;  // smoothed render position
    bool hasPosition = false;
    // Mina: the enemy her Penalty primed, and how long is left of it.
    uint32_t primedId = 0;
    float primedMs = 0, primedRadius = 0;
    float castMs = 0;  // time left in the cast animation
    float castTotalMs = 0;
    // Auto-attack wind-up left (until the hit lands). Classic orders hold
    // still and keep the target through it, as the server commits to it.
    float swingHoldMs = 0;
    float castDirX = 1, castDirY = 0;
    int castSlot = 0;
    uint32_t castCount = 0;   // increments on every cast (alternating anims)
    uint8_t castVariant = 0;  // which form the server threw (Wade's punches)
    float gcdTotalMs = Arena::GLOBAL_COOLDOWN_MS;  // the GCD he is in, whole
    bool castAlt = false;     // cast while holding (resource maxed): alt form
    float deadMs = 0;         // time spent down (death animation)
    float hitMs = 1e9f;       // time since the last hit taken (hit animation)
    float hitFlashMs = 0;
    float animTime = 0;  // seconds, drives bob / walk cycle
    // Hitstop: the swing holds on a melee hit. actionSeconds is the clock
    // attack clips run on; it stands still while hitStopMs runs.
    float hitStopMs = 0;
    float actionSeconds = 0;
    float shieldBubbleMs = 0;
    uint8_t shieldTheme = 0;
    float lastSeenMs = 0;
    // Rolling counters by the hero (issue #104): damage taken and healing
    // received since the fight started, summed while it goes on. Each
    // resets once it has been quiet for ROLL_QUIET_MS and faded out.
    // `Shown` values count up toward the totals so a burst reads as one.
    float rollTaken = 0, rollTakenShown = 0, rollTakenQuietMs = 1e9f;
    float rollHealed = 0, rollHealedShown = 0, rollHealedQuietMs = 1e9f;
    // Since the last hit worth flagging on the crew frame (BIG_HIT_FRACTION
    // of max health in one blow), and since the last heal Isaac's Blessing
    // echoed to them.
    float bigHitMs = 1e9f;
    float echoMs = 1e9f;
  };
  // Rolling counters stay up this long after the last number, then fade
  // over ROLL_FADE_MS.
  static constexpr float ROLL_QUIET_MS = 1500.0f;
  static constexpr float ROLL_FADE_MS = 450.0f;
  // A single hit of at least this share of max health flashes the frame.
  static constexpr float BIG_HIT_FRACTION = 0.12f;

  // "I need help" calls from the crew (HelpPingPacket), newest last.
  struct HelpPing {
    uint32_t playerId = 0;
    float x = 0, y = 0;  // where they stood when they called
    float ageMs = 0;
  };
  static constexpr float HELP_PING_LIFE_MS = 6000.0f;
  const std::vector<HelpPing>& helpPings() const { return pings; }
  // The newest call from this player still showing, or nullptr.
  const HelpPing* helpPingFrom(uint32_t playerId) const;

  struct EnemyView {
    NetworkEnemyState state;
    float x = 0, y = 0;
    bool hasPosition = false;
    bool faceLeft = false;
    float attackMs = 0;  // windup animation time left
    float attackTotalMs = 0;
    float strikeMs = 0;  // short lunge after the windup ends
    float aimX = 0, aimY = 0;
    float hitFlashMs = 0;
    float hitMs = 1e9f;  // time since the last hit taken
    bool dying = false;
    float deathMs = 0;  // time since death started
    float animTime = 0;
    float hitStopMs = 0;  // held by a melee hit: frozen, shaking
    bool heldUnhurt = false;  // held because its blow missed: no shaking
    float lastSeenMs = 0;
    float air = 0;  // 0 on the ground .. 1 at the top of a knock-up
    float hopMs = 0;  // popped up by a blow: looks only, it is not knocked up
  };

  // One-shot effects (slash, cone, burst, ring, beam, trail, tether, puff,
  // telegraphs, lobs). Meaning of the fields follows GameEventPacket.
  struct Fx {
    GameEventKind kind;
    float x, y, x2, y2;
    float value, value2;
    uint8_t param;
    VfxTheme theme;
    float ageMs = 0;
    float lifeMs = 300;
    uint32_t ownerId = 0;  // Slash: the swinging player; holds with them.
                           // Anything of Wade's: him
    uint8_t moment = 0;    // Wade: an Arena::WadeMoment
    Arena::MinaMoment mina = Arena::MinaMoment::None; // Mina's, and only hers
    uint32_t minaId = 0;                              // whose
    Arena::VolgoreMoment volgore = Arena::VolgoreMoment::None;  // his; ownerId
  };

  struct Projectile {
    uint32_t id;
    float x, y, vx, vy;
    float radius;
    float ageMs = 0, lifeMs = 1000;
    VfxTheme theme;
    uint8_t sprite;
    bool fromEnemy;
  };

  struct Zone {
    uint32_t id;
    float x, y, radius;
    float ageMs = 0, lifeMs = 1000;
    VfxTheme theme;
    uint8_t variant;
    bool fromEnemy;
    uint32_t ownerId = 0;
    float dirX = 0.0f, dirY = 0.0f;  // facing (Kade's mirrors)
  };

  struct FloatText {
    float x, y;
    std::string text;
    uint32_t color;  // 0xAABBGGRR (ImGui order)
    float size = 16.0f;
    float ageMs = 0, lifeMs = 900;
    float driftX = 0;
    // Numbers are personal (a human's call, 2026-12-01): only yours show,
    // as scrolling text beside your hero. 0: a world word (IMMUNE...),
    // drawn where it happened; 1: outgoing (by = who dealt or healed);
    // 2: incoming damage (on = who took it).
    uint8_t lane = 0;
    uint32_t by = 0, on = 0;
    // A world word (lane 0) only for `by` and `on` ("Stunned").
    bool personal = false;
    // A poise word (BREAK 1, STAGGERED 2, SHATTER 3) for enemy `poiseOn`:
    // one at a time per enemy, the strongest wins. 0: not a poise word.
    uint8_t poiseRank = 0;
    uint32_t poiseOn = 0;
  };

  struct Banner {
    std::string title;
    std::string subtitle;
    uint32_t color = 0xFFFFFFFF;
    float ageMs = 0, lifeMs = 3200;
  };

  bool hasMatch() const { return matchReceived; }
  const MatchStatePacket& match() const { return matchState; }
  Arena::MatchPhase phase() const {
    return static_cast<Arena::MatchPhase>(matchState.phase);
  }
  const MatchPlayerState* matchPlayer(uint32_t playerId) const;

  const std::unordered_map<uint32_t, PlayerView>& players() const {
    return playerViews;
  }
  // MILES' terminals (miles-kit.md): what each shows, and the names the
  // local one can type.
  const std::unordered_map<uint32_t, TerminalStatePacket>& terminals() const {
    return terminalStates;
  }
  const TerminalStatePacket* terminalOf(uint32_t playerId) const {
    auto it = terminalStates.find(playerId);
    return it == terminalStates.end() ? nullptr : &it->second;
  }
  const TerminalNamesPacket& terminalNames() const { return namesToType; }
  const std::unordered_map<uint32_t, EnemyView>& enemies() const {
    return enemyViews;
  }
  const std::vector<Fx>& effects() const { return fx; }
  const std::vector<Projectile>& projectiles() const { return shots; }
  const std::vector<Zone>& zones() const { return groundZones; }
  const std::vector<FloatText>& floatTexts() const { return texts; }
  const std::vector<Banner>& banners() const { return bannerQueue; }
  // Who is playing on this client (callouts about you are louder).
  void setLocalPlayer(uint32_t playerId) { localPlayerId = playerId; }
  float nowMs() const { return timeMs; }
  // The connection was lost and made again: forget the old session's
  // heroes, foes, effects, banners, log and meters. The match state stays
  // until the new one arrives, so no phase banner plays twice.
  void resetForReconnect() {
    terminalStates.clear();
    namesToType = TerminalNamesPacket{};
    playerViews.clear();
    enemyViews.clear();
    fx.clear();
    shots.clear();
    groundZones.clear();
    texts.clear();
    meters.clear();
    cursors.clear();
    meterNumbers = Meters::Book{};
    bannerQueue.clear();
    pings.clear();
    logLines.clear();
    downCooldowns.clear();
    reveals.clear();
  }

  // Damage and healing meter, per hero (training mode shows yours). A fight
  // starts on the first hit and ends after 5 s with nothing dealt; the last
  // fight's numbers stay up until the next one starts.
  struct Meter {
    float damage = 0, healing = 0;
    float startMs = 0, lastMs = -1e9f;
    float seconds() const {
      return std::max(1.0f, (lastMs - startMs) / 1000.0f);
    }
  };
  static constexpr float METER_IDLE_MS = 5000.0f;
  const Meter* meterFor(uint32_t playerId) const {
    auto it = meters.find(playerId);
    return it == meters.end() ? nullptr : &it->second;
  }

  // The combat log: every hit on a hero (CombatLogPacket, named), every
  // heal and every down, newest last. The scrolling log (L) and the death
  // recap read it.
  struct LogLine {
    float atMs = 0;
    uint8_t kind = 0;      // CombatLogKind, or LOG_HEAL / LOG_DOWN
    uint32_t heroId = 0;   // who it happened to
    uint32_t otherId = 0;  // the enemy, or the healer
    float amount = 0;
    float healthAfter = -1;  // -1: not known (heals)
    std::string who, what;   // the enemy's name and its mechanic
  };
  static constexpr uint8_t LOG_HEAL = 10;
  static constexpr uint8_t LOG_DOWN = 11;
  static constexpr size_t LOG_MAX = 500;
  const std::deque<LogLine>& combatLog() const { return logLines; }
  // What happened to `heroId` in the `windowMs` up to their last down,
  // oldest first (empty if they have not gone down).
  std::vector<LogLine> deathRecap(uint32_t heroId,
                                  float windowMs = 6000.0f) const;
  // The recap's other question: what could they still have pressed? Their
  // own buttons with a cooldown of RECAP_COOLDOWN_MS or more (no
  // auto-attack, as the sim's "own ready") at the moment they went down,
  // ready ones first, then the rest by time left.
  struct CooldownAtDown {
    std::string name;
    float leftMs = 0;  // 0: it was ready
  };
  static constexpr float RECAP_COOLDOWN_MS = 3000.0f;
  // A death recap, the fields and labels of the sim's (tests/sim_metrics.h,
  // SIM_METRICS.md "Death recaps"), built from the combat log only.
  struct Recap {
    bool down = false;        // false: they have not gone down
    std::string killingBlow;  // "Iron Juggernaut: Rivet Spray"
    float killingAmount = 0;
    std::vector<std::pair<std::string, float>> sources;  // last 5 s, most first
    float biggest = 0;
    std::string biggestFrom;
    float hpTrail[6] = {};  // health share 5, 4, ... 0 s before
    std::vector<CooldownAtDown> cooldowns;
  };
  static constexpr float RECAP_WINDOW_MS = 5000.0f;
  Recap recapOf(uint32_t heroId) const;
  // What a hit is called in the recap: "<enemy>: <mechanic>", or whichever
  // of the two it has (the sim's "<mob>: <mechanic>").
  static std::string recapSource(const LogLine& line);
  static std::vector<CooldownAtDown> longCooldowns(const PlayerState& state);
  // Those cooldowns at `heroId`'s last down (empty if they have not gone
  // down, or their kit has none).
  std::vector<CooldownAtDown> cooldownsAtDown(uint32_t heroId) const;

  // Hero select in a co-op lobby: each player's hover and highlighted hero
  // (LobbyCursorPacket), by player id. Their locked-in pick is in match().
  const std::unordered_map<uint32_t, LobbyCursorPacket>& lobbyCursors() const {
    return cursors;
  }

  // The meters' numbers: every hero this run, by source and fight.
  const Meters::Book& meterBook() const { return meterNumbers; }
  float nowSeconds() const { return timeMs / 1000.0f; }

  // Stats for the HUD / debugging
  uint32_t eventsReceived() const { return eventCount; }

 private:
  bool matchReceived = false;
  MatchStatePacket matchState;
  std::unordered_map<uint32_t, PlayerView> playerViews;
  std::unordered_map<uint32_t, EnemyView> enemyViews;
  std::vector<Fx> fx;
  std::vector<Projectile> shots;
  std::vector<Zone> groundZones;
  std::vector<FloatText> texts;
  std::unordered_map<uint32_t, Meter> meters;
  std::unordered_map<uint32_t, LobbyCursorPacket> cursors;
  Meters::Book meterNumbers;
  void meterAdd(uint32_t by, float damage, float healing);
  std::vector<Banner> bannerQueue;
  uint32_t localPlayerId = 0;
  std::vector<HelpPing> pings;
  std::unordered_map<uint32_t, TerminalStatePacket> terminalStates;
  TerminalNamesPacket namesToType;
  std::deque<LogLine> logLines;
  std::unordered_map<uint32_t, std::vector<CooldownAtDown>> downCooldowns;
  void addLogLine(LogLine line);
  float timeMs = 0.0f;
  std::vector<Reveal> reveals;
  uint32_t eventCount = 0;
  uint8_t lastPhase = 255;

  void onPacket(const NetworkPacketReceivedEvent& e);
  void onUpdate(const UpdateEvent& e);
  void onStateUpdate(const StateUpdatePacket& packet);
  void onEnemyUpdate(const EnemyStateUpdatePacket& packet);
  void onGameEvent(const GameEventPacket& packet);
  bool hasPoiseWord(uint32_t enemyId) const;
  void showPoiseWord(uint32_t enemyId, uint8_t rank, FloatText word);
};
