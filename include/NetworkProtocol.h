#pragma once

#include <cassert>
#include <cstdint>
#include <string>
#include <vector>

#include "ArenaData.h"
#include "transport/PasswordAuth.h"

enum class PacketType : uint8_t {
  ClientInput = 1,
  StateUpdate = 2,
  PlayerJoined = 3,
  PlayerLeft = 4,
  EnemyStateUpdate = 5,
  EnemyDamaged = 6,
  EnemyDied = 7,
  AttackEnemy = 8,
  PlayerDied = 9,
  PlayerRespawned = 10,
  InventoryUpdate = 11,
  UseItem = 12,
  EquipItem = 13,
  ItemSpawned = 14,        // Server → Client (broadcast)
  ItemPickupRequest = 15,  // Client → Server
  ItemPickedUp = 16,       // Server → Client (broadcast)
  EffectApplied = 17,      // Server → Client (broadcast)
  EffectRemoved = 18,      // Server → Client (broadcast)
  EffectUpdate = 19,       // Server → Client (broadcast)
  CharacterSelected = 20,  // Client → Server
  ObjectiveState = 21,     // Server → Client (broadcast objective status)
  ObjectiveInteract = 22,  // Client → Server (request to interact)
  ShipLocation = 23,       // Server → Client (ship/home base position)
  GameEvent = 24,          // Server → Client (ability casts, VFX, damage)
  MatchState = 25,         // Server → Client (round, zone, ship, scores)
  InfusionSlot = 26,       // Client → Server (slot an infusion)
  PlayerReady = 27,        // Client → Server (ready up in lobby/intermission)
  DebugCommand = 28,       // Client → Server (playtest shortcuts)
  ShipUpgrade = 29,        // Client → Server (spend banked scrap on a tier)
  InfusionCombine = 30,    // Client → Server (two infusions → next grade)
  AbandonMatch = 31,       // Client → Server (left to the menu for good)
  BuildFieldStation = 32,  // Client → Server (spend scrap: suit in the wild)
  HelpPing = 33,           // Both ways: "I need help" (server stamps who/where)
  CombatLog = 34,          // Server → Client: a hero lost health (who, what)
  MapInfo = 35,            // Server → Client, first on join: the map it hosts
  LobbyCursor = 36,    // Both ways: a player's hover and pick in hero select
  MeterLedger = 37,    // Server → Client: a hero's meter numbers by ability
  Hello = 38,          // Client → Server, first: the client's rejoin token
  Welcome = 39,        // Server → Client: the token to keep (a fresh join)
  Rejoined = 40,       // Server → Client: you are back on your hero
  RestartRun = 41,     // Client → Server: the host starts the run over
  CameraMoment = 42,   // Server → Client: the scripted camera moment running
  RunRecap = 43,       // Server → Client: the won run's numbers, once
  TerminalKey = 44,    // Client → Server: a key typed into MILES' terminal
  TerminalState = 45,  // Server → Client: what a MILES' terminal shows
  TerminalNames = 46   // Server → that MILES: who can be named on it
};

// Game packets and the password handshake (PasswordAuth, 0xA0-0xA4) share
// channel 0 and are told apart by the first byte. A PacketType at or above
// the first auth byte would be read as an auth packet (this once broke CI),
// so the newest packet type, TerminalNames, must stay below it. When you add a
// packet type, make it the new last one here.
static_assert(static_cast<uint8_t>(PacketType::TerminalNames) <
                  PasswordAuth::OPEN,
              "PacketType reached the first byte reserved for auth packets "
              "(PasswordAuth::OPEN, 0xA0): a game packet would be mistaken "
              "for a password handshake packet");

// Ability buttons carried in ClientInputPacket::buttons (held state).
namespace InputButtons {
constexpr uint8_t Primary = 0x01;    // LMB
constexpr uint8_t Secondary = 0x02;  // RMB
constexpr uint8_t Special = 0x04;    // Q
constexpr uint8_t Mobility = 0x08;   // LSHIFT
constexpr uint8_t Core = 0x10;       // E
// MPLUS_SPIKE.md: the server maps keys to slots per kit layout.
constexpr uint8_t Ultimate = 0x20;  // R
constexpr uint8_t Flash = 0x40;     // D
constexpr uint8_t CoreF = 0x80;     // F (a nine-slot kit's core)
}  // namespace InputButtons

// ClientInputPacket::controlFlags
namespace ControlFlags {
// Modern (WASD / controller) controls: a swing roots the hero until it ends
// and cannot be cancelled. Without it (classic, click-to-move), moving before
// the release cancels the swing and moving after it skips the follow-through.
constexpr uint8_t Modern = 0x01;
// attackTargetId is one of Kade's mirrors (a zone id), not an enemy.
constexpr uint8_t TargetMirror = 0x02;
constexpr uint8_t TargetAlly = 0x04;
}  // namespace ControlFlags

// PlayerState::flags
namespace PlayerFlags {
constexpr uint8_t Dead = 0x01;
constexpr uint8_t MoveLocked = 0x02;  // dash / forced motion: do not predict
constexpr uint8_t Rooted = 0x04;      // stunned / snared: input moves nothing
constexpr uint8_t Charging = 0x08;    // holding a charge or channel
constexpr uint8_t Hidden = 0x10;      // stealth / intangible / blade form
constexpr uint8_t Stunned = 0x20;
constexpr uint8_t SoulSpent = 0x40;  // battle-rezzed once: no second rez
}  // namespace PlayerFlags

// NetworkEnemyState::flags
namespace EnemyFlags {
constexpr uint8_t Stunned = 0x01;
constexpr uint8_t Confused = 0x02;
constexpr uint8_t Elite = 0x04;
constexpr uint8_t AttackingShip = 0x08;
constexpr uint8_t Grappled = 0x10;  // held by a player: drawn lifted
constexpr uint8_t HeldLow = 0x20;   // held at chest height (bear hug)
constexpr uint8_t Airborne = 0x40;  // knocked up: drawn in the air
// Per kind: a Juggernaut healing (drawn glowing), a Behemoth Braced.
constexpr uint8_t Regenerating = 0x80;
constexpr uint8_t Braced = 0x80;
// A Mythic+ Brute (a grunt) winding up a Crushing Blow.
constexpr uint8_t HeavyBlow = 0x80;
}  // namespace EnemyFlags

// NetworkEnemyState::flags2 (EnemyFlags is full).
namespace EnemyFlags2 {
// With Grappled: locked in a tie-up on the ground in front of the holder
// (El Presidente's Lucha Libre), not lifted.
constexpr uint8_t TiedUp = 0x01;
// A Channeler (issue #110): channelling its rally (the windup byte is the
// cast's progress), just interrupted, or the rally just went off.
constexpr uint8_t Channeling = 0x02;
constexpr uint8_t Interrupted = 0x04;
constexpr uint8_t Rallying = 0x08;
// Going for the ship (a raider), not a hero (#118: the target plate says so).
constexpr uint8_t OnShip = 0x10;
// A Diver (issue #107) reuses the Channeler's bits (it never channels):
// mid-leap, latched on its victim (mauling), or caught (killed by control).
// While it marks a victim it is in Attack with the windup byte filling and
// targetId = the victim.
constexpr uint8_t DiverLeaping = 0x02;
constexpr uint8_t DiverLatched = 0x04;
constexpr uint8_t DiverCaught = 0x08;
// A Warden (issue #108) reuses them too: its prisoners are all free
// (exposed). A prisoner: freed (fleeing); while chained, its targetId is
// its Warden's id (for the chain drawn between them).
constexpr uint8_t WardenExposed = 0x02;
constexpr uint8_t PrisonerFreed = 0x02;
// A Hex totem (#126) reuses them: planted (its field is live), and which
// debuff its field keeps on (HexDebuffMask >> HexDebuffShift: the
// Enemy::HexDebuff). While it plants it is in Attack with the windup byte.
constexpr uint8_t HexPlanted = 0x02;
// Boss 1, the Iron Juggernaut (instance): Breached, drawn with its armour
// cracked (the Breached body).
constexpr uint8_t JuggernautBreached = 0x02;
constexpr uint8_t HexDebuffMask = 0x0C;
constexpr int HexDebuffShift = 2;
// A Burner (#126): on fire (its aura burns), or quenched (Brittle).
constexpr uint8_t BurnerBurning = 0x02;
constexpr uint8_t BurnerQuenched = 0x04;
// Taunted: held on its holder whatever the threat (#106 taunts).
constexpr uint8_t Taunted = 0x20;
constexpr uint8_t DroppedCivilianProps = 0x40;
// Mythic+ pack spike: on a Channeler's body, a Hexer (its casts are hard
// casts, stopped only by an Interrupt).
constexpr uint8_t Hexer = 0x80;
}  // namespace EnemyFlags2

// NetworkEnemyState::flags3 (poise, ZEPHYR_KIT.md).
namespace EnemyFlags3 {
constexpr uint8_t Winded = 0x01;      // poise past POISE_WINDED
constexpr uint8_t OffBalance = 0x02;  // broken: takes more damage
constexpr uint8_t HeavyPoise = 0x04;  // a boss or the Behemoth: bigger bar
constexpr uint8_t StormCell = 0x08;   // Zephyr's Storm Cell is on it
constexpr uint8_t Egg = 0x10;         // an instance egg, not hatched yet
}  // namespace EnemyFlags3

struct ClientInputPacket {
  PacketType type = PacketType::ClientInput;
  uint32_t inputSequence;
  bool moveLeft;
  bool moveRight;
  bool moveUp;
  bool moveDown;
  uint8_t buttons = 0;  // InputButtons bitmask (held state)
  float aimX = 0.0f;    // cursor position in world space
  float aimY = 0.0f;
  // Analog movement (click-to-move steering), -127..127 per axis. When
  // either is non-zero it replaces the four direction flags.
  int8_t moveX = 0;
  int8_t moveY = 0;
  // The enemy to auto-attack (0 = none). See Player::attackTargetId.
  uint32_t attackTargetId = 0;
  uint8_t controlFlags = 0;  // ControlFlags
  // The ally an ally-targeted ability goes to (a heal): the crewmate whose
  // body or crew frame is under the cursor, else the selected crewmate; 0
  // for none. See Player::hoverAllyId.
  uint32_t hoverAllyId = 0;
  // The enemy on the target plate (0 = none), whether or not the hero is
  // auto-attacking it. See Player::selectedEnemyId.
  uint32_t selectedEnemyId = 0;
};
// hoverAllyId with this bit: the crewmate is only selected, not under the
// cursor (something under the cursor, such as Isaac's lantern, comes first).
constexpr uint32_t HOVER_ALLY_SELECTED = 0x80000000u;
// Size: 30 bytes (1 + 4 + 1 + 1 + 4 + 4 + 1 + 1 + 4 + 1 + 4 + 4)
constexpr size_t CLIENT_INPUT_BYTES = 30;

struct PlayerState {
  uint32_t playerId;
  float x, y;
  float vx, vy;
  float health;
  uint8_t r, g, b;
  uint32_t lastInputSequence;  // Last input sequence processed by server

  // Arena combat state
  float maxHealth = 0.0f;
  float shield = 0.0f;
  uint8_t characterId = 0;
  uint8_t flags = 0;       // PlayerFlags bitmask
  float speedMult = 1.0f;  // movement multiplier the client must predict with
  float aimX = 0.0f;       // cursor world position (drives facing)
  float aimY = 0.0f;
  uint8_t charge = 0;        // 0-255 charge progress
  uint8_t chargeSlot = 255;  // slot being charged/channelled (255 = none)
  uint8_t gcd = 0;  // global cooldown left, in Arena::GCD_STEP_MS
  uint16_t cooldowns[15] = {};  // remaining, in 10ms units (Arena::SLOT_COUNT)
  uint8_t resource = 0;         // kit-specific meter, 0-255
  // A point the kit owns in the world and a prop it has set down (Nyx: her
  // nanite swarm and her CRT), with a kit-specific mode byte (NyxMode).
  float kitX = 0.0f, kitY = 0.0f;
  float propX = 0.0f, propY = 0.0f;
  uint8_t kitMode = 0;
  uint8_t kitMeter = 0;  // a second kit meter (Mina: energy, 0-100)
  // Another player the kit is joined to, 0 = none (Isaac: the ally carrying
  // his Blessing, so every client can show who is blessed).
  uint32_t linkId = 0;
  // Boss marks on this hero, so every client can show them: the Altar
  // Fiend's Hellbrand stacks and the seconds until they burst.
  uint8_t hellbrand = 0;
  uint8_t hellbrandSecs = 0;
  // More kit-specific bits (Wade: the combination in progress,
  // Arena::Tuning::wadeComboPunch).
  uint16_t kitDetail = 0;
};
constexpr size_t PLAYER_STATE_BYTES = 113;

struct StateUpdatePacket {
  PacketType type = PacketType::StateUpdate;
  uint32_t serverTick;
  std::vector<PlayerState> players;
};

struct PlayerJoinedPacket {
  PacketType type = PacketType::PlayerJoined;
  uint32_t playerId;
  uint8_t r, g, b;
};

struct PlayerLeftPacket {
  PacketType type = PacketType::PlayerLeft;
  uint32_t playerId;
};

struct PlayerDiedPacket {
  PacketType type = PacketType::PlayerDied;
  uint32_t playerId;
};

struct PlayerRespawnedPacket {
  PacketType type = PacketType::PlayerRespawned;
  uint32_t playerId;
  float x, y;  // Respawn position
};

// Enemy-related packets

struct NetworkEnemyState {
  uint32_t id;
  uint8_t type;   // EnemyType enum
  uint8_t state;  // EnemyState enum
  float x, y;
  float vx, vy;
  float health;
  float maxHealth;
  uint8_t flags = 0;   // EnemyFlags bitmask
  uint8_t windup = 0;  // 0-255 progress of the current attack telegraph
  uint8_t flags2 = 0;  // EnemyFlags2 bitmask
  // Training mode: 0 a real enemy, 1 a target dummy, 2 the tank dummy.
  uint8_t dummy = 0;
  // Poise (ZEPHYR_KIT.md): how full its bar is (0-255 of its max), and
  // EnemyFlags3. storm: the poise Zephyr's Storm Cell on it has stored
  // (whole points, capped at 255).
  uint8_t poise = 0;
  uint8_t flags3 = 0;
  uint8_t storm = 0;
  // Instances (INSTANCE_0.md): what the enemy is there (Arena::InstanceMob,
  // 0 = not an instance mob). The client draws its body, tint and size.
  uint8_t mob = 0;
  // Wade's Worn Down on it (Arena::Tuning::wadePackWorn), 0 for none.
  uint8_t worn = 0;
  // Aggro (#118 E2): the hero it is fighting (0 = none, or the ship) and
  // the top of its threat table, biggest first. Threat is rounded.
  uint32_t targetId = 0;
  static constexpr int NET_THREAT_SLOTS = 4;
  uint8_t threatCount = 0;
  uint32_t threatPlayer[NET_THREAT_SLOTS] = {};
  uint16_t threat[NET_THREAT_SLOTS] = {};
  float threatOf(uint32_t playerId) const {
    for (int i = 0; i < threatCount; i++) {
      if (threatPlayer[i] == playerId) return threat[i];
    }
    return 0.0f;
  }
};
// Fixed bytes per enemy; each threat entry adds ENEMY_THREAT_BYTES.
constexpr size_t ENEMY_STATE_BYTES = 44;
constexpr size_t ENEMY_THREAT_BYTES = 6;

struct EnemyStateUpdatePacket {
  PacketType type = PacketType::EnemyStateUpdate;
  std::vector<NetworkEnemyState> enemies;
};

struct AttackEnemyPacket {
  PacketType type = PacketType::AttackEnemy;
  uint32_t enemyId;
  float damage;
};

// Dead code - EnemyDamagedPacket is never used
// TODO: Remove entirely if combat damage system doesn't need it
// struct EnemyDamagedPacket {
//   PacketType type = PacketType::EnemyDamaged;
//   uint32_t enemyId;
//   float newHealth;
//   uint32_t attackerId;
// };

struct EnemyDiedPacket {
  PacketType type = PacketType::EnemyDied;
  uint32_t enemyId;
  uint32_t killerId;
};

// Inventory-related packets

struct NetworkItemStack {
  uint32_t itemId;
  int32_t quantity;
};

struct InventoryUpdatePacket {
  PacketType type = PacketType::InventoryUpdate;
  uint32_t playerId;
  NetworkItemStack inventory[20];  // Fixed size inventory
  NetworkItemStack equipment[2];   // Weapon and armor slots
};

struct UseItemPacket {
  PacketType type = PacketType::UseItem;
  uint8_t slotIndex;  // Inventory slot to use
};

struct EquipItemPacket {
  PacketType type = PacketType::EquipItem;
  uint8_t inventorySlot;  // Source inventory slot
  uint8_t equipmentSlot;  // 0 = weapon, 1 = armor (255 = unequip)
};

// World item packets

struct ItemSpawnedPacket {
  PacketType type = PacketType::ItemSpawned;
  uint32_t worldItemId;  // Unique ID for this world item instance
  uint32_t itemId;       // ItemDefinition ID
  float x, y;            // World position
};

struct ItemPickupRequestPacket {
  PacketType type = PacketType::ItemPickupRequest;
  uint32_t worldItemId;  // Which world item to pick up
};

struct ItemPickedUpPacket {
  PacketType type = PacketType::ItemPickedUp;
  uint32_t worldItemId;  // Item that was picked up
  uint32_t playerId;     // Who picked it up
};

// Effect-related packets

struct EffectAppliedPacket {
  PacketType type = PacketType::EffectApplied;
  uint32_t targetId;   // Player or Enemy ID
  bool isEnemy;        // true = enemy, false = player
  uint8_t effectType;  // EffectType enum
  uint8_t stacks;
  float remainingDuration;  // Milliseconds
  uint32_t sourceId;        // Who applied it
};
// Size: 16 bytes (1 + 4 + 1 + 1 + 1 + 4 + 4)

struct EffectRemovedPacket {
  PacketType type = PacketType::EffectRemoved;
  uint32_t targetId;
  bool isEnemy;
  uint8_t effectType;
};
// Size: 7 bytes (1 + 4 + 1 + 1)

struct NetworkEffect {
  uint8_t effectType;
  uint8_t stacks;
  float remainingDuration;
  uint8_t mark = 0;     // EffectMark: the ability it is shown as
  uint16_t markMs = 0;  // time left on that
};

struct EffectUpdatePacket {
  PacketType type = PacketType::EffectUpdate;
  uint32_t targetId;
  bool isEnemy;
  std::vector<NetworkEffect> effects;
};
// Size: Variable (1 + 4 + 1 + 2 + effectCount * 9)

// Character selection packet
struct CharacterSelectedPacket {
  PacketType type = PacketType::CharacterSelected;
  uint32_t characterId;  // Character ID (1-19)
};
// Size: 5 bytes (1 + 4)

// Objective-related packets

struct ObjectiveStatePacket {
  PacketType type = PacketType::ObjectiveState;
  uint32_t objectiveId;
  uint8_t objectiveType;   // ObjectiveType enum
  uint8_t objectiveState;  // ObjectiveState enum
  float x, y;              // Position
  float radius;            // Interaction radius
  float progress;          // 0.0 - 1.0
  int32_t enemiesRequired;
  int32_t enemiesKilled;
  float depositX, depositY;  // Deposit point for AlienScrapyard
};
// Size: 39 bytes (1 + 4 + 1 + 1 + 4 + 4 + 4 + 4 + 4 + 4 + 4 + 4)

struct ObjectiveInteractPacket {
  PacketType type = PacketType::ObjectiveInteract;
  uint32_t objectiveId;  // Which objective to interact with (0 = nearest)
};
// Size: 5 bytes (1 + 4)

struct ShipLocationPacket {
  PacketType type = PacketType::ShipLocation;
  float x, y;  // World position of the ship (home base)
};
// Size: 9 bytes (1 + 4 + 4)

// ---------------------------------------------------------------------------
// Arena packets
// ---------------------------------------------------------------------------

// Everything the client needs to draw combat: the server resolves abilities
// and tells clients what happened. The meaning of x/y/x2/y2/value/value2
// depends on `kind` (see comments).
enum class GameEventKind : uint8_t {
  // sourceId = caster. param = slot, param2 = theme. x2,y2 = aim point.
  // value = animation lock in ms. value2 (auto-attacks) = ms until the hit
  // lands: the swing's release point.
  AbilityCast = 1,
  // Melee arc: x,y origin; x2,y2 direction; value radius; value2 arc degrees.
  // sourceId = the swinging player (0 = none): the trail holds with their
  // hitstop. param 1 = sweeps from their right to their left.
  Slash = 2,
  // Filled sector: same fields as Slash.
  Cone = 3,
  // Filled circle flash at x,y; value radius.
  Burst = 4,
  // Expanding ring at x,y; value radius.
  Ring = 5,
  // Line from x,y to x2,y2; value width; value2 duration ms.
  Beam = 6,
  // extraId = projectile id. x,y origin; x2,y2 velocity (px/s); value radius;
  // value2 lifetime ms. param2 = theme, param = sprite variant.
  ProjectileSpawn = 7,
  // extraId = projectile id; x,y = where it ended.
  ProjectileEnd = 8,
  // Arcing lob from x,y to x2,y2; value radius; value2 flight time ms.
  Lob = 9,
  // extraId = zone id; x,y centre; value radius; value2 duration ms.
  ZoneSpawn = 10,
  ZoneEnd = 11,
  // Warning marker: circle at x,y radius value, fills over value2 ms.
  TelegraphCircle = 12,
  // Warning marker: sector, origin x,y, direction x2,y2, value radius,
  // value2 duration ms, param = half angle in degrees.
  TelegraphCone = 13,
  // Trail from x,y to x2,y2.
  DashTrail = 14,
  // Damage number at x,y: value amount. param: 1 = crit, 2 = to a player,
  // 8 = glanced off armour.
  // sourceId/sourceIsEnemy identify the victim (for hit flash).
  Damage = 15,
  // Heal number at x,y: value amount. sourceId = healed player, extraId =
  // the healer (0 = none). param 1 = an echo of another heal (Isaac's
  // Blessing passing part of a heal on to the blessed ally).
  Heal = 16,
  // Floating status text at x,y. param = EffectType.
  EffectText = 17,
  // Enemy starts an attack animation. sourceId = enemy. value = windup ms.
  EnemyAttack = 18,
  // Tether between x,y and x2,y2 for value2 ms.
  Tether = 19,
  // Screen banner. param = Announcement.
  Announcement = 20,
  // Enemy spawn puff at x,y.
  SpawnPuff = 21,
  // Shield bubble on player sourceId for value2 ms.
  ShieldBubble = 22,
  // An effect verb (see EffectVerb): the moments builds are made of.
  // sourceId/sourceIsEnemy = the target, at x,y. param = EffectVerb,
  // param2 = EffectType (the result). value = stacks before, value2 =
  // stacks after. Spread / Apply: extraId = where it came from (same kind
  // as the target for Spread; a player for Apply), at x2,y2.
  // Corrupt / Purify: extraId = the EffectType it was before.
  // Detonate: value = stacks consumed, value2 = blast radius.
  EffectVerb = 23,
  // A melee hit held for a beat. sourceId = attacker (a player), extraId =
  // the enemy hit. value = how long the attacker's swing holds (ms), value2
  // = how long the target holds.
  HitStop = 24,
  // A recovered probe scans: the land within value px of x,y is mapped
  // (explored in every client's fog), objectives there included.
  Reveal = 25,
  // Refused ability: sourceId = caster, param = slot, x,y = caster position.
  CannotCast = 26,
  // An auto-attack swing was cancelled before its hit landed (a move order,
  // a new target, a stun). sourceId = the player: clients cut the swing.
  AttackCancelled = 27,
  // A Playmaker's play (#120): one ability use caught 3+ enemies. sourceId
  // = the Playmaker, extraId = their characterId, at x,y. value = crew
  // damage dealt to the caught enemies in the window, param = enemies
  // caught, param2 = of them killed.
  PlayMade = 28,
  // An enemy's poise broke (ZEPHYR_KIT.md). sourceId = the enemy, extraId =
  // the hero whose poise broke it, at x,y. param 1 = a heavy (a boss or the
  // Behemoth): Off Balance only, no Stun.
  PoiseBreak = 29,
  // A cast with a cast time began (AbilityInfo::castMs). sourceId = caster,
  // param = slot, value = how long it takes (ms), x2,y2 = aim point. The
  // AbilityCast follows when it completes; a CastStopped if it does not.
  CastStart = 30,
  // The cast sourceId started was stopped before it completed.
  CastStopped = 31,
  // A role's moment, called out on screen (RoleMoment below, in param).
  // sourceId = the hero, extraId = the ally saved (Save), at x,y.
  // value = damage (Burst), enemies held (Pull); value2 = seconds (Pull).
  RoleMoment = 32,
  // Client-only (never sent): impact flash where a hit landed.
  HitSpark = 200
};

// GameEventKind::RoleMoment's param: what each role's best moment is.
namespace RoleMoment {
constexpr uint8_t Burst = 1;  // the Striker's opening burst
constexpr uint8_t Save = 2;   // a hit that would have downed an ally did not
constexpr uint8_t Pull = 3;   // the Defender holds the whole pack, early
// Not an event: the Playmaker's PLAY MADE (GameEventKind::PlayMade) as the
// run recap names it (RunRecapMoment::kind).
constexpr uint8_t Play = 4;
}  // namespace RoleMoment

// What happened to an effect (GameEventKind::EffectVerb, param).
enum class EffectVerb : uint8_t {
  Apply = 1,     // put on a target by someone, deliberately
  Amplify = 2,   // stacks multiplied in place
  Spread = 3,    // copied from one target to another
  Detonate = 4,  // stacks consumed for a burst of damage
  Corrupt = 5,   // a buff flipped into its mirrored debuff
  Purify = 6     // a debuff flipped into its mirrored buff
};

// Colour themes for VFX (GameEventPacket::param2).
enum class VfxTheme : uint8_t {
  Neutral = 0,
  Brew = 1,     // amber
  Steel = 2,    // white/silver
  Holy = 3,     // gold
  Wind = 4,     // cyan
  Poison = 5,   // green
  Psychic = 6,  // magenta
  Ice = 7,      // pale blue
  Fire = 8,     // orange
  Blood = 9,    // red
  Shadow = 10,  // violet
  Heal = 11,    // mint
  Danger = 12,  // enemy telegraph red
  Nanite = 13,  // magenta pixels: Nyx's swarm
  Optic = 14,   // VHS blue with magenta streaks: Kade's visor and mirrors
  Biomass = 15  // glowing cyan: Jeff's harvested biomass and its discharge
};

enum class Announcement : uint8_t {
  RoundStart = 1,
  ZoneShrinking = 2,
  ReturnToShip = 3,
  ShipUnderAttack = 4,
  ShipTurretsOnline = 5,  // retired: the scrap-banked ship gun is gone
  Intermission = 6,
  BossIncoming = 7,
  Victory = 8,
  Defeat = 9,
  PlayerDown = 10,
  PlayerRevived = 11,
  ScrapDelivered = 12,
  ObjectiveComplete = 13,
  ScrapSalvaged = 14,
  RoofTurretOnline = 15,  // a repaired Derelict Turret stands up on the roof
  ShipUpgraded = 16,      // banked scrap built the ship's next tier
  // An enemy question arrives (F6, #119): what it is and who answers it.
  QuestionBehemoth = 17,
  QuestionChanneler = 18,
  QuestionJuggernaut = 19,
  QuestionDiver = 20,
  QuestionWarden = 21,
  QuestionBruiser = 22,  // H4 (#126)
  QuestionHexTotem = 23,
  QuestionBurner = 24
};

struct GameEventPacket {
  PacketType type = PacketType::GameEvent;
  GameEventKind kind = GameEventKind::Burst;
  uint32_t sourceId = 0;
  bool sourceIsEnemy = false;
  float x = 0.0f, y = 0.0f;
  float x2 = 0.0f, y2 = 0.0f;
  float value = 0.0f;
  float value2 = 0.0f;
  uint8_t param = 0;
  uint8_t param2 = 0;
  uint32_t extraId = 0;
};
// Size: 37 bytes

constexpr int MATCH_MAX_PLAYERS = 8;

// CPU actors use IDs above client and training ally IDs.
constexpr uint32_t FIRST_CPU_PLAYER_ID = 0x40000000u;
inline bool isCpuPlayer(uint32_t playerId) {
  return playerId >= FIRST_CPU_PLAYER_ID;
}

struct MatchPlayerState {
  uint32_t playerId = 0;
  uint8_t characterId = 0;
  int32_t score = 0;
  uint16_t kills = 0;
  uint8_t deaths = 0;
  uint8_t ready = 0;
  uint8_t coreGenus = 0;  // Arena::Genus
  uint8_t corePart = 0;   // Arena::InfusionPart
  uint8_t coreGrade = 1;  // Arena::GRADE_*
  // Suit nodes, indexed like Arena::suitNode (genus 0 = empty). Only filled
  // nodes go on the wire.
  uint8_t nodeGenus[Arena::MAX_SUIT_NODES] = {};
  uint8_t nodePart[Arena::MAX_SUIT_NODES] = {};
  uint8_t nodeGrade[Arena::MAX_SUIT_NODES] = {};
  // Unslotted infusion items by genus (index genus - 1), part and grade
  // (index grade - 1).
  uint8_t inventory[Arena::GENUS_COUNT][Arena::PART_COUNT][Arena::GRADE_COUNT] =
      {};
  // The grade rules' view of this suit (attunement, ascension, slotBlock).
  // Points into this struct: do not keep it past a copy.
  Arena::SuitSlots suitSlots(Arena::Genus* genusBuffer) const {
    for (int i = 0; i < Arena::MAX_SUIT_NODES; i++) {
      genusBuffer[i] = static_cast<Arena::Genus>(nodeGenus[i]);
    }
    Arena::SuitSlots suit;
    suit.core = static_cast<Arena::Genus>(coreGenus);
    suit.coreGrade = coreGrade;
    suit.nodeGenus = genusBuffer;
    suit.nodeGrade = nodeGrade;
    return suit;
  }
  uint8_t scrapCarried = 0;     // Arena::Tuning::SCRAP_CARRY_MAX at most
  float reviveProgress = 0.0f;  // 0-1 while being revived
  int32_t setupScore = 0;       // of `score`, earned as setup credit (#120)
  uint16_t plays = 0;           // plays made (#120)
  // Run totals for the live meters (whole points): damage to enemies, and
  // healing applied (to others and to self).
  uint32_t damageDone = 0;
  uint32_t healingDone = 0;
  int32_t preventedScore = 0;  // of `score`, for damage kept off the crew
  uint16_t saves = 0;          // crewmates kept standing (Tuning::SAVE_*)
  uint16_t rating = 0;         // score as a percent of par for their role
};

// A field station in play tonight (MatchStatePacket::stations).
struct FieldStationState {
  float x = 0.0f, y = 0.0f;
  uint32_t builderId = 0;
};

struct MatchStatePacket {
  PacketType type = PacketType::MatchState;
  uint8_t phase = 0;  // Arena::MatchPhase
  uint8_t round = 0;  // 1-based
  uint8_t roundCount = 0;
  float timeRemaining = 0.0f;  // seconds left in the current phase
  float shipHealth = 0.0f;
  float shipMaxHealth = 0.0f;
  float shipX = 0.0f, shipY = 0.0f;
  float zoneRadius = 0.0f;
  uint16_t scrapBanked = 0;
  uint8_t shipTier = 0;  // Arena::Tuning::SHIP_TIER_*: 0 crashed .. 2 fort
  uint32_t bossId = 0;
  // Roof turrets (Arena::Tuning::ROOF_TURRET_*): bit i set = turret i is
  // standing; its barrel heading (0-255 = a full turn clockwise from
  // straight down); and its recoil (255 = just fired, falls to 0).
  uint8_t roofTurrets = 0;
  uint8_t roofAim[Arena::Tuning::ROOF_TURRET_COUNT] = {};
  uint8_t roofRecoil[Arena::Tuning::ROOF_TURRET_COUNT] = {};
  // Which genus holds each region of the planet this match (0 = none);
  // see Arena::regionGenus. Sent as nibbles.
  uint8_t regionGenus[Arena::REGION_SLOTS] = {};
  std::vector<MatchPlayerState> players;
  // Field stations standing tonight (intermission only; issue #45).
  std::vector<FieldStationState> stations;
  // Instances (--instance, INSTANCE_0.md). instance: 1 while a run is on.
  // forces: the enemy forces killed so far, of forcesRequired. runClock:
  // seconds since the run began (shown; no stakes yet). doorsOpen: bit n =
  // door n is open. deaths: hero deaths this run. finished: 1 won (the
  // last boss down), 2 wiped. restartIn: seconds until a fresh run.
  uint8_t instance = 0;
  uint16_t forces = 0;
  uint16_t forcesRequired = 0;
  float runClock = 0.0f;
  uint8_t doorsOpen = 0;
  uint16_t deaths = 0;
  uint8_t finished = 0;
  uint8_t restartIn = 0;
  // The way out of a won run (RunExit.h): exitStage 0 none, 1 open, 2
  // leaving (countdown), 3 the b-roll, 4 the title. exitHere of exitCounted
  // living humans stand in the ring at (exitX, exitY).
  uint8_t exitStage = 0;
  uint8_t exitCountdown = 0;
  uint8_t exitHere = 0;
  uint8_t exitCounted = 0;
  float exitX = 0.0f, exitY = 0.0f;
  // The host (MatchDirector::hostId): in a co-op lobby, they press Start.
  uint32_t hostId = 0;
  // Hosted run (MatchDirector::fullCrewHumans): humans who must lock in
  // before it starts by itself, 0 when the lobby starts the old way.
  uint8_t crewNeeded = 0;
};

struct InfusionSlotPacket {
  PacketType type = PacketType::InfusionSlot;
  uint8_t genus = 0;  // Arena::Genus
  uint8_t part = 0;   // Arena::InfusionPart
  uint8_t node = 0;   // Arena::suitNode index, or Arena::CORE_NODE
  uint8_t grade = 1;  // Arena::GRADE_*
};

// Combine two infusions of one genus and grade from the pack into one of
// the next grade. The result keeps targetPart (specs/infusion-grades.md).
struct InfusionCombinePacket {
  PacketType type = PacketType::InfusionCombine;
  uint8_t genus = 0;       // Arena::Genus
  uint8_t grade = 1;       // grade of the two inputs
  uint8_t targetPart = 0;  // Arena::InfusionPart that survives
  uint8_t otherPart = 0;   // Arena::InfusionPart used up
};

// Spend banked scrap on the ship's next tier (intermission only).
struct ShipUpgradePacket {
  PacketType type = PacketType::ShipUpgrade;
};

// A player who left to the main menu gives up their place in the running
// match (no Rejoin). When nobody is playing it any more, it resets.
struct AbandonMatchPacket {
  PacketType type = PacketType::AbandonMatch;
};

// An instance run, from the entrance again, for the whole crew. Only the
// host's counts (MatchDirector::hostId).
struct RestartRunPacket {
  PacketType type = PacketType::RestartRun;
};

// The scripted camera moment the server is running (CameraMoment.h), sent
// every tick while it runs and a few times as it ends. index: 1-based into the
// moment table (0 = none); elapsed: seconds into it on the server's clock.
// Every client plays that moment from that time, so every screen is in step,
// and a client that joins late, or misses packets, picks it up from the next.
struct CameraMomentPacket {
  PacketType type = PacketType::CameraMoment;
  uint8_t index = 0;
  float elapsed = 0.0f;
};
// Size: 6 bytes (1 + 1 + 4)
constexpr size_t CAMERA_MOMENT_BYTES = 6;

// The numbers of a won run, sent once (reliably) when the last boss falls and
// again to anyone who joins or rejoins while the ending is up. They are the
// server's own count, taken at the win, so every screen shows the same
// thing (docs/design/DECISIONS.md, "Run recap"). One row per hero that took
// part (a player, or a CPU), at most RUN_RECAP_MAX_ROWS; one moment per role
// that happened, at most RUN_RECAP_MAX_MOMENTS.
constexpr int RUN_RECAP_MAX_ROWS = 8;
constexpr int RUN_RECAP_MAX_MOMENTS = 4;
struct RunRecapRow {
  uint32_t playerId = 0;
  uint8_t characterId = 0;  // the hero they played (their last, if they left)
  uint8_t cpu = 0;          // 1: a CPU hero
  uint8_t deaths = 0;       // times this hero went down this run
  uint32_t damage = 0;      // to enemies, after armour (the meters' number)
  uint32_t healing = 0;     // health restored to anyone (the meters' number)
};
struct RunRecapMoment {
  uint8_t kind = 0;     // RoleMoment::Burst / Save / Pull / Play
  uint32_t heroId = 0;  // who (a playerId in the rows)
  uint16_t count = 0;   // how many times this hero did it this run
  uint16_t value = 0;   // Burst: damage; Pull: enemies held
  uint16_t tenths = 0;  // Pull: seconds, in tenths
};
struct RunRecapPacket {
  PacketType type = PacketType::RunRecap;
  // Which run, for a client to tell this one from one it has shown: the
  // meters' run number restarts with every server process, so the number is
  // paired with a per-process random epoch.
  uint16_t run = 0;
  uint32_t epoch = 0;
  float clock = 0.0f;   // the run's time as the HUD shows it, penalties in
  uint16_t deaths = 0;  // the whole crew's total, listed or not
  // The whole crew's totals, from every hero that took part, so the crew row
  // is honest when more heroes took part than there are rows.
  uint32_t crewDamage = 0;
  uint32_t crewHealing = 0;
  uint8_t more = 0;  // heroes that took part but have no row
  std::vector<RunRecapRow> rows;
  std::vector<RunRecapMoment> moments;
};
// 1 + 2 + 4 + 4 + 2 + 4 + 4 + 1 + 1 + 1, then 15 per row and 11 per moment.
constexpr size_t RUN_RECAP_HEAD = 24;
constexpr size_t RUN_RECAP_ROW = 15;
constexpr size_t RUN_RECAP_MOMENT = 11;
constexpr size_t RUN_RECAP_MAX_BYTES = RUN_RECAP_HEAD +
                                       RUN_RECAP_MAX_ROWS * RUN_RECAP_ROW +
                                       RUN_RECAP_MAX_MOMENTS * RUN_RECAP_MOMENT;

// "I need help" (one key). The client sends it bare; the server stamps the
// sender and where they stand, rate-limits it, and sends it to everyone,
// so the whole crew sees and hears the call.
struct HelpPingPacket {
  PacketType type = PacketType::HelpPing;
  uint32_t playerId = 0;
  float x = 0.0f, y = 0.0f;
};
constexpr size_t HELP_PING_BYTES = 13;
// One call per player per this long; more is noise, not information.
constexpr float HELP_PING_COOLDOWN_MS = 3000.0f;

// MILES' terminal (MilesTerminal.h, docs/design/miles-kit.md). The server
// runs it; the client sends every key and draws what comes back, showing the
// letters it has typed since at once.
struct TerminalKeyPacket {
  PacketType type = PacketType::TerminalKey;
  uint8_t key = 0;       // a MilesTerm key code
  uint8_t walkKeys = 0;  // 1: W and D walk (modern controls), so they never
                         // open the terminal
  uint32_t sequence = 0;
  uint32_t hoverAllyId = 0;  // as in ClientInputPacket, at this key
};
constexpr size_t TERMINAL_KEY_BYTES = 1 + 1 + 1 + 4 + 4;

struct TerminalStatePacket {
  PacketType type = PacketType::TerminalState;
  uint32_t playerId = 0;
  uint32_t ackSequence = 0;  // the last key this includes
  uint8_t open = 0;
  uint8_t channel = 0;  // the ability slot that opened it
  uint8_t flags = 0;    // MilesTerm::FLAG_*, armed with the Shift keys
  uint8_t searching = 0;
  uint8_t fizzled = 0;      // a typo: no more keystroke effects on this line
  uint8_t offGhost = 0;     // Q used for something else: Flow State held at 0
  uint8_t validLength = 0;  // of body; the rest is a typo
  uint8_t outOfRange = 0;   // the keys reach nobody
  uint16_t streak = 0;      // Flow State
  std::string target;       // the name before the prompt
  std::string body;
  std::string ghost;
  std::string goesTo;   // who the command goes to, if that is not `target`
  std::string message;  // what the terminal answered
  std::string query;    // reverse search
  std::vector<uint32_t> firewalls;  // heroes with one up
};
constexpr size_t TERMINAL_TEXT_MAX = 80;
constexpr size_t TERMINAL_FIREWALLS_MAX = 16;

struct TerminalNamesPacket {
  PacketType type = PacketType::TerminalNames;
  struct Name {
    uint32_t id = 0;
    uint8_t enemy = 0;
    std::string name;
  };
  std::vector<Name> names;
};
constexpr size_t TERMINAL_NAMES_MAX = 32;

// A hero lost health: who did it and with what, for the combat log and the
// death recap. Names travel as text (what a player reads), cut to fit.
namespace CombatLogKind {
constexpr uint8_t Hit = 1;     // an enemy's hit or mechanic
constexpr uint8_t Dot = 2;     // Wound or Poison ticking
constexpr uint8_t Shared = 3;  // a crewmate's hit passed on to this hero
constexpr uint8_t Other = 4;   // anything else (a kit's own cost, the zone)
}  // namespace CombatLogKind
constexpr size_t COMBAT_LOG_NAME = 24;
struct CombatLogPacket {
  PacketType type = PacketType::CombatLog;
  uint8_t kind = CombatLogKind::Hit;
  uint32_t heroId = 0;
  uint32_t sourceId = 0;  // the enemy (0: none)
  float amount = 0.0f;    // what the hit was worth, shields included
  float healthAfter = 0.0f;
  char who[COMBAT_LOG_NAME] = {};   // the enemy's name ("" for none)
  char what[COMBAT_LOG_NAME] = {};  // the mechanic ("" for a plain hit)
};
constexpr size_t COMBAT_LOG_BYTES = 1 + 1 + 4 + 4 + 4 + 4 + 2 * COMBAT_LOG_NAME;

// The map the server hosts and how it runs it, sent to each client first
// thing on join, so a client loads the server's map whatever flags it was
// started with (PLAYTEST.md).
namespace MapMode {
constexpr uint8_t Arena = 0;
constexpr uint8_t Instance = 1;
constexpr uint8_t Training = 2;
constexpr uint8_t PackTrial = 3;
}  // namespace MapMode
constexpr size_t MAP_INFO_PATH_MAX = 200;
struct MapInfoPacket {
  PacketType type = PacketType::MapInfo;
  uint8_t mode = MapMode::Arena;
  std::string path;  // e.g. assets/maps/instance0.tmx
};
// Hero select in a co-op lobby: what a player's mouse is on and which hero
// they have highlighted, so everyone sees everyone choose. The client sends
// its own (playerId ignored); the server stamps the sender and relays it to
// every client, and sends the latest of each to a player who joins.
struct LobbyCursorPacket {
  PacketType type = PacketType::LobbyCursor;
  uint32_t playerId = 0;
  uint8_t hoverId = 0;  // character under the mouse, 0 = none
  uint8_t pickId = 0;   // character highlighted (not yet locked in), 0 = none
};
constexpr size_t LOBBY_CURSOR_SIZE = 7;  // 1 + 4 + 1 + 1

// The meters: what one hero has done this run, by the button that did it
// (AbilitySystem::Ledger, whole points). Source n < Arena::SLOT_COUNT is an
// ability slot; METER_SOURCE_OTHER is passives, guards and reactions;
// METER_SOURCE_BREAK is what poise breaks did. Sent about twice a second
// while the numbers move. `run` counts runs: a new value means the numbers
// started again from zero.
constexpr int METER_SOURCE_OTHER = Arena::SLOT_COUNT;
constexpr int METER_SOURCE_BREAK = Arena::SLOT_COUNT + 1;
constexpr int METER_SOURCES = Arena::SLOT_COUNT + 2;
struct MeterLedgerPacket {
  PacketType type = PacketType::MeterLedger;
  uint32_t heroId = 0;
  uint16_t run = 0;
  uint32_t damage[METER_SOURCES] = {};      // to enemies, after armour
  uint32_t healing[METER_SOURCES] = {};     // health restored to anyone
  uint32_t threat[METER_SOURCES] = {};      // threat generated
  uint16_t interrupts[METER_SOURCES] = {};  // enemy casts stopped
};
// Rejoin mid-run (docs/design/DECISIONS.md, "Rejoin mid-run keeps your
// place"). A client keeps a token on disk and says it first thing after
// MapInfo (Hello, token 0: none yet). The server answers Welcome with the
// token to keep, or, when the token belongs to a hero held for a rejoin,
// Rejoined: that hero is this client's again. A Rejoined client drops
// what it had heard and gets the newcomer's welcome again, as that hero.
struct HelloPacket {
  PacketType type = PacketType::Hello;
  uint64_t token = 0;
};
struct WelcomePacket {
  PacketType type = PacketType::Welcome;
  uint64_t token = 0;
};
struct RejoinedPacket {
  PacketType type = PacketType::Rejoined;
  uint32_t playerId = 0;    // the hero's id, now this client's
  uint8_t characterId = 0;  // its hero
  uint64_t token = 0;
};
constexpr size_t HELLO_SIZE = 9, WELCOME_SIZE = 9, REJOINED_SIZE = 14;

// 1 + 4 + 2 + 1 (count), then per source with any number: 1 + 4 * 3 + 2.
constexpr size_t METER_LEDGER_HEAD = 8;
constexpr size_t METER_LEDGER_ENTRY = 15;

// Copies a name into a packet's field, cut to fit and always terminated.
inline void setCombatLogName(char (&field)[COMBAT_LOG_NAME], const char* name) {
  size_t i = 0;
  for (; name && name[i] != 0 && i + 1 < COMBAT_LOG_NAME; i++)
    field[i] = name[i];
  for (; i < COMBAT_LOG_NAME; i++) field[i] = 0;
}

// Set up a field station where you camped (intermission, away from the
// ship). The server places it at your position and takes the scrap.
struct BuildFieldStationPacket {
  PacketType type = PacketType::BuildFieldStation;
};

struct PlayerReadyPacket {
  PacketType type = PacketType::PlayerReady;
  uint8_t ready = 1;
  // 1: this client runs admin mode (AdminMode.h). Only the lobby of a hosted
  // run reads it. A convenience switch, not security. Size: 3 bytes.
  uint8_t admin = 0;
};
constexpr size_t PLAYER_READY_BYTES = 3;

enum class DebugCommandKind : uint8_t {
  SkipPhase = 1,      // jump to the next phase
  GiveInfusions = 2,  // one of every infusion item
  SpawnWave = 3,      // spawn a pack around the player
  ToggleGodMode = 4,
  SpawnBoss = 5,
  KillAll = 6,
  EffectLab = 7,        // arg = EffectLabAction
  RoofTurrets = 8,      // stand up both roof turrets and knock 60% off the hull
  SpawnJuggernaut = 9,  // a Juggernaut where the player is aiming
  SpawnBehemoth = 10,   // a Behemoth where the player is aiming
  SpawnChanneler = 11,  // a Channeler and its pack where the player aims
  SpawnDiver = 12,      // a Diver where the player aims (issue #107)
  SpawnWarden = 13,     // a Warden and its prisoners (issue #108)
  // Mythic+ pack trial (MPLUS_SPIKE.md): freeze the round, heal the crew,
  // and drop a fresh pack where the player aims.
  PackTrial = 14,
  // An enemy question where the player aims; arg = its Arena::EnemyKind
  // (the H4 questions, #126: Bruiser, Hex totem, Burner).
  SpawnQuestion = 15
};

// Effect lab: drive each effect verb by hand to judge how it looks.
// Targets are picked near the cursor.
enum class EffectLabAction : uint8_t {
  SpawnAllies = 1,     // two training allies beside you (they never die)
  SpawnCrowd = 2,      // a big pack of Venoxarid grunts at the cursor
  Poison = 3,          // poison the enemy nearest the cursor
  AmplifyPoison = 4,   // multiply its poison
  SpreadPoison = 5,    // spread it to everything around it
  DetonatePoison = 6,  // detonate every poisoned enemy near the cursor
  Empower = 7,         // empower yourself
  AmplifyEmpower = 8,  // multiply your Empowered
  SpreadEmpower = 9,   // share it with nearby allies
  EnrageEnemy = 10,    // stack big buffs on the enemy nearest the cursor
  Corrupt = 11,        // flip that enemy's buffs into debuffs
  AfflictAllies = 12,  // debuff your allies
  Purify = 13,         // flip your allies' debuffs into buffs
  WoundAllies = 14     // every other crewmate down to 30% health (one hit)
};

struct DebugCommandPacket {
  PacketType type = PacketType::DebugCommand;
  uint8_t command = 0;
  uint8_t arg = 0;
};

// Serialization functions
std::vector<uint8_t> serialize(const GameEventPacket& packet);
std::vector<uint8_t> serialize(const MatchStatePacket& packet);
std::vector<uint8_t> serialize(const InfusionSlotPacket& packet);
std::vector<uint8_t> serialize(const PlayerReadyPacket& packet);
std::vector<uint8_t> serialize(const DebugCommandPacket& packet);
GameEventPacket deserializeGameEvent(const uint8_t* data, size_t size);
MatchStatePacket deserializeMatchState(const uint8_t* data, size_t size);
InfusionSlotPacket deserializeInfusionSlot(const uint8_t* data, size_t size);
PlayerReadyPacket deserializePlayerReady(const uint8_t* data, size_t size);
std::vector<uint8_t> serialize(const ShipUpgradePacket& packet);
ShipUpgradePacket deserializeShipUpgrade(const uint8_t* data, size_t size);
std::vector<uint8_t> serialize(const AbandonMatchPacket& packet);
AbandonMatchPacket deserializeAbandonMatch(const uint8_t* data, size_t size);
std::vector<uint8_t> serialize(const CameraMomentPacket& packet);
CameraMomentPacket deserializeCameraMoment(const uint8_t* data, size_t size);
std::vector<uint8_t> serialize(const RestartRunPacket& packet);
RestartRunPacket deserializeRestartRun(const uint8_t* data, size_t size);
std::vector<uint8_t> serialize(const RunRecapPacket& packet);
RunRecapPacket deserializeRunRecap(const uint8_t* data, size_t size);
std::vector<uint8_t> serialize(const BuildFieldStationPacket& packet);
BuildFieldStationPacket deserializeBuildFieldStation(const uint8_t* data,
                                                     size_t size);
std::vector<uint8_t> serialize(const HelpPingPacket& packet);
HelpPingPacket deserializeHelpPing(const uint8_t* data, size_t size);
std::vector<uint8_t> serialize(const TerminalKeyPacket& packet);
TerminalKeyPacket deserializeTerminalKey(const uint8_t* data, size_t size);
std::vector<uint8_t> serialize(const TerminalStatePacket& packet);
std::vector<uint8_t> serialize(const TerminalNamesPacket& packet);
// These two hold text: false for a message that is cut short or too long.
bool deserialize(const uint8_t* data, size_t size, TerminalStatePacket& out);
bool deserialize(const uint8_t* data, size_t size, TerminalNamesPacket& out);
std::vector<uint8_t> serialize(const CombatLogPacket& packet);
CombatLogPacket deserializeCombatLog(const uint8_t* data, size_t size);
std::vector<uint8_t> serialize(const MapInfoPacket& packet);
MapInfoPacket deserializeMapInfo(const uint8_t* data, size_t size);
std::vector<uint8_t> serialize(const LobbyCursorPacket& packet);
LobbyCursorPacket deserializeLobbyCursor(const uint8_t* data, size_t size);
std::vector<uint8_t> serialize(const MeterLedgerPacket& packet);
MeterLedgerPacket deserializeMeterLedger(const uint8_t* data, size_t size);
std::vector<uint8_t> serialize(const HelloPacket& packet);
HelloPacket deserializeHello(const uint8_t* data, size_t size);
std::vector<uint8_t> serialize(const WelcomePacket& packet);
WelcomePacket deserializeWelcome(const uint8_t* data, size_t size);
std::vector<uint8_t> serialize(const RejoinedPacket& packet);
RejoinedPacket deserializeRejoined(const uint8_t* data, size_t size);
std::vector<uint8_t> serialize(const InfusionCombinePacket& packet);
InfusionCombinePacket deserializeInfusionCombine(const uint8_t* data,
                                                 size_t size);
DebugCommandPacket deserializeDebugCommand(const uint8_t* data, size_t size);

std::vector<uint8_t> serialize(const ClientInputPacket& packet);
std::vector<uint8_t> serialize(const StateUpdatePacket& packet);
std::vector<uint8_t> serialize(const PlayerJoinedPacket& packet);
std::vector<uint8_t> serialize(const PlayerLeftPacket& packet);
std::vector<uint8_t> serialize(const PlayerDiedPacket& packet);
std::vector<uint8_t> serialize(const PlayerRespawnedPacket& packet);
std::vector<uint8_t> serialize(const EnemyStateUpdatePacket& packet);
std::vector<uint8_t> serialize(const AttackEnemyPacket& packet);
// std::vector<uint8_t> serialize(const EnemyDamagedPacket& packet);  // Dead
// code
std::vector<uint8_t> serialize(const EnemyDiedPacket& packet);
std::vector<uint8_t> serialize(const InventoryUpdatePacket& packet);
std::vector<uint8_t> serialize(const UseItemPacket& packet);
std::vector<uint8_t> serialize(const EquipItemPacket& packet);
std::vector<uint8_t> serialize(const ItemSpawnedPacket& packet);
std::vector<uint8_t> serialize(const ItemPickupRequestPacket& packet);
std::vector<uint8_t> serialize(const ItemPickedUpPacket& packet);
std::vector<uint8_t> serialize(const EffectAppliedPacket& packet);
std::vector<uint8_t> serialize(const EffectRemovedPacket& packet);
std::vector<uint8_t> serialize(const EffectUpdatePacket& packet);
std::vector<uint8_t> serialize(const CharacterSelectedPacket& packet);
std::vector<uint8_t> serialize(const ObjectiveStatePacket& packet);
std::vector<uint8_t> serialize(const ObjectiveInteractPacket& packet);
std::vector<uint8_t> serialize(const ShipLocationPacket& packet);

// Deserialization functions
ClientInputPacket deserializeClientInput(const uint8_t* data, size_t size);
StateUpdatePacket deserializeStateUpdate(const uint8_t* data, size_t size);
PlayerDiedPacket deserializePlayerDied(const uint8_t* data, size_t size);
PlayerRespawnedPacket deserializePlayerRespawned(const uint8_t* data,
                                                 size_t size);
PlayerJoinedPacket deserializePlayerJoined(const uint8_t* data, size_t size);
PlayerLeftPacket deserializePlayerLeft(const uint8_t* data, size_t size);
EnemyStateUpdatePacket deserializeEnemyStateUpdate(const uint8_t* data,
                                                   size_t size);
AttackEnemyPacket deserializeAttackEnemy(const uint8_t* data, size_t size);
// EnemyDamagedPacket deserializeEnemyDamaged(const uint8_t* data, size_t size);
// // Dead code
EnemyDiedPacket deserializeEnemyDied(const uint8_t* data, size_t size);
InventoryUpdatePacket deserializeInventoryUpdate(const uint8_t* data,
                                                 size_t size);
UseItemPacket deserializeUseItem(const uint8_t* data, size_t size);
EquipItemPacket deserializeEquipItem(const uint8_t* data, size_t size);
ItemSpawnedPacket deserializeItemSpawned(const uint8_t* data, size_t size);
ItemPickupRequestPacket deserializeItemPickupRequest(const uint8_t* data,
                                                     size_t size);
ItemPickedUpPacket deserializeItemPickedUp(const uint8_t* data, size_t size);
EffectAppliedPacket deserializeEffectApplied(const uint8_t* data, size_t size);
EffectRemovedPacket deserializeEffectRemoved(const uint8_t* data, size_t size);
EffectUpdatePacket deserializeEffectUpdate(const uint8_t* data, size_t size);
CharacterSelectedPacket deserializeCharacterSelected(const uint8_t* data,
                                                     size_t size);
ObjectiveStatePacket deserializeObjectiveState(const uint8_t* data,
                                               size_t size);
ObjectiveInteractPacket deserializeObjectiveInteract(const uint8_t* data,
                                                     size_t size);
ShipLocationPacket deserializeShipLocation(const uint8_t* data, size_t size);

// Helper functions for binary I/O
void writeUint32(std::vector<uint8_t>& buffer, uint32_t value);
void writeInt32(std::vector<uint8_t>& buffer, int32_t value);
void writeUint16(std::vector<uint8_t>& buffer, uint16_t value);
void writeFloat(std::vector<uint8_t>& buffer, float value);
void writeUint8(std::vector<uint8_t>& buffer, uint8_t value);

uint32_t readUint32(const uint8_t* data);
int32_t readInt32(const uint8_t* data);
uint16_t readUint16(const uint8_t* data);
float readFloat(const uint8_t* data);
uint8_t readUint8(const uint8_t* data);
