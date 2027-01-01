#pragma once

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "Effect.h"
#include "Ground.h"

// Shared (client + server) game data for the playable prototype: genera,
// enemy kinds, character kits and infusion descriptions. Pure data, no
// behaviour. Behaviour lives in AbilitySystem / CharacterKits / EnemySystem /
// MatchDirector on the server; the client only reads this for HUD and
// rendering.

namespace Arena {

// ---------------------------------------------------------------------------
// Genera
// ---------------------------------------------------------------------------

enum class Genus : uint8_t {
  None = 0,
  Venoxarid = 1,     // poison
  Cerebrian = 2,     // psychic
  Frigidariant = 3,  // ice
  Magnarok = 4       // fire
};
constexpr int GENUS_COUNT = 4;

const char* genusName(Genus g);

// The four genera each own a quadrant of the map around the ship.
// Angle is atan2(dy, dx) from the ship in screen space (y down).
Genus genusForDirection(float dx, float dy);

// The planet's regions (TerrainGrid "Region" layer, 1..REGION_SLOTS-1) are
// dealt a genus at the start of every match, so where each genus lives is
// a discovery, not a fact you learn once. Region 0 (sea, void, maps
// without regions) falls back to genusForDirection around the ship.
constexpr int REGION_SLOTS = 16;
inline Genus regionGenus(const uint8_t* table, int region, float dxFromShip,
                         float dyFromShip) {
  if (region > 0 && region < REGION_SLOTS && table[region] != 0) {
    return static_cast<Genus>(table[region]);
  }
  return genusForDirection(dxFromShip, dyFromShip);
}

// The genus whose aliens actually spawn in a genus's territory. Only genera
// with real models are fielded; until the other three get theirs, every
// territory is held by Venoxarid thugs. The territory still decides which
// infusion drops there (docs/design/DECISIONS.md, 2026-11-15).
Genus fieldedGenus(Genus territory);

// ---------------------------------------------------------------------------
// Enemies
// ---------------------------------------------------------------------------

enum class EnemyTier : uint8_t { Swarmer = 0, Caster = 1, Brute = 2, Boss = 3 };

// Order matters: (genus - 1) * 3 + tier for the twelve regular kinds.
//
// The roster is being simplified one genus at a time, to one street thug
// per genus plus its elite (docs/design/DECISIONS.md, 2026-11-15).
// Venoxarid is done: every Venoxarid spawn is a VenoxaridGrunt, and
// Venomire and Serpentide are retired. Their slots stay so the numbering
// (and the network value of every other kind) does not move.
enum class EnemyKind : uint8_t {
  VenoxaridGrunt = 0,
  Venomire = 1,    // retired: never spawned
  Serpentide = 2,  // retired: never spawned
  Psymite = 3,
  Cerebrax = 4,
  Synaptogon = 5,
  Glacili = 6,
  Cryothor = 7,
  Frosthulm = 8,
  Emberclad = 9,
  Pyroclast = 10,
  Lavaforge = 11,
  Boss = 12,
  // City civilians: never attack, flee from players, drop loot as normal
  // (docs/design/DECISIONS.md, 2026-11-28).
  VenoxaridGrandma = 13,
  VenoxaridKid = 14,
  VenoxaridBusinessman = 15,
  // The Striker's question (issue #111, specs/enemy-roles.md): armoured,
  // regenerates whenever nobody is hitting it.
  VenoxaridJuggernaut = 16,
  // The Defender's question (issue #109): marches on the ship, stops for
  // whoever stands in its way, winded (Braced) when held long enough.
  VenoxaridBehemoth = 17,
  // The Playmaker's question (issue #110): plants behind its pack and
  // channels a rally that heals and enrages it, unless it is interrupted.
  VenoxaridChanneler = 18,
  // The Playmaker's clutch question (issue #107): stalks out of sight,
  // leaps on the most isolated hero and mauls them. Damage and effects do
  // nothing; any control (stun, snare, slow, grab, knock-up, a real shove
  // or pull) catches it and kills it on the spot.
  VenoxaridDiver = 19,
  // The Winger's question (issue #108): the Warden drags withered
  // prisoners on chains. Debuffs put on it move onto them, and while any
  // is chained it shrugs off most damage. Heal beside a prisoner to free
  // it (it drops something and flees); with none left it is exposed.
  VenoxaridWarden = 20,
  // A Warden's prisoner: not an enemy. Nothing targets or hits it.
  VenoxaridPrisoner = 21,
  // The Defender's second question (#126): hits very hard and loads its
  // target with Wound, Weakened and Vulnerable. It hunts whoever cannot
  // stand firm (Tuning::BRUISER_*) unless someone stands in front of it.
  VenoxaridBruiser = 22,
  // The Winger's second question (#126): carried in by its pack and
  // planted beside the crew, it keeps one debuff on everyone in its field.
  // A Winger's heal on someone in the field burns it out; a purify there
  // turns it into a buff zone; damage breaks it, slowly (Tuning::HEX_*).
  VenoxaridHexTotem = 23,
  // Magnarok's twist (#126): burns everyone around it. Driven or kited to
  // the water's edge it is quenched: the fire goes out and it turns
  // Brittle (Tuning::BURNER_*).
  MagnarokBurner = 24,
  Count = 25
};

struct EnemyKindDef {
  const char* name;
  Genus genus;
  EnemyTier tier;
  float maxHealth;
  float speed;        // pixels / second
  float radius;       // collision + hit radius
  float damage;       // per hit
  float attackRange;  // distance at which it starts an attack
  float windupMs;     // telegraph time before the hit lands
  float cooldownMs;   // time between attacks
  int score;          // points for the kill
  float drawScale;    // sprite scale on the client
};

const EnemyKindDef& enemyDef(EnemyKind kind);
// The name a player reads (assets/text: enemy.<name>). enemyDef().name is
// the engine's id for the kind (sprites, logs) and stays in English.
const char* enemyName(EnemyKind kind);
// The kind a genus fields for a tier. A simplified genus fields its grunt
// for every tier.
EnemyKind enemyKindFor(Genus genus, EnemyTier tier);
// A civilian never attacks; it runs from players.
bool isCivilian(EnemyKind kind);
// A Warden's prisoner (issue #108): never targeted, hit or counted.
inline bool isPrisoner(EnemyKind kind) {
  return kind == EnemyKind::VenoxaridPrisoner;
}
// True for a genus on the simplified roster (a grunt and its elite).
bool hasThugRoster(Genus genus);

// What being elite does to an enemy. A thug's elite is its own, bigger
// character with its own model; any other elite is the same body, tougher.
struct EliteTuning {
  float health;       // times the kind's health
  float damage;       // times the kind's damage
  float size;         // times the kind's radius (and, for thugs, height)
  float speed;        // times the kind's speed
  float attackRange;  // times the kind's attack range
};
const EliteTuning& eliteTuning(EnemyKind kind);

// The baked sprite-forge actor (assets/sprites/actors/) that draws this
// enemy. An elite thug has its own sheet, already drawn at elite size.
const char* enemyActorName(EnemyKind kind, bool elite);
bool eliteHasOwnActor(EnemyKind kind);

// ---------------------------------------------------------------------------
// Abilities / kits
// ---------------------------------------------------------------------------

enum class AbilitySlot : uint8_t {
  Primary = 0,    // LMB
  Secondary = 1,  // RMB (hold)
  Special = 2,    // Q
  Mobility = 3,   // LSHIFT
  Core = 4,       // E (granted by the first infusion)
  // Twelve-slot kits (docs/design/VOLGORE_KIT.md): Q W E R D F, and each
  // with Shift. On a twelve-slot kit, slots 1-3 are Q W E; the core and
  // Flash have no key for now.
  ShiftQ = 5,
  ShiftW = 6,
  ShiftE = 7,
  Ultimate = 8,  // R
  Flash = 9,     // D on a classic kit: everyone's suit blink
  KitD = 10,
  KitF = 11,
  ShiftR = 12,
  ShiftD = 13,
  ShiftF = 14
};
constexpr int SLOT_COUNT = 15;
constexpr int KIT_SLOT_COUNT = 4;
// The global cooldown a twelve-slot kit's rotation spells share.
constexpr float GLOBAL_COOLDOWN_MS = 600.0f;
// A kit may set its own (Wade's punches, Judas); none is longer than this. The
// wire carries it in 12 ms steps (under a frame at 60 fps), so the bar shows
// the real wait and Wade's whole Liver Shot take (2.5 s) fits.
constexpr float GCD_STEP_MS = 12.0f;
constexpr float GCD_LONGEST_MS = 255.0f * GCD_STEP_MS;

enum class AbilityMode : uint8_t {
  Tap = 0,     // fires on press; primary repeats while held
  Charge = 1,  // hold to charge, fires on release
  Channel = 2  // fires repeatedly while held
};

struct AbilityInfo {
  const char* name;
  const char* description;
  float cooldownMs;
  AbilityMode mode;
  float maxChargeMs;  // Charge: time to full charge. Channel: repeat interval.
  // Shown on the HUD button when the name is too long for it (two lines of
  // about nine characters). nullptr: the name is short enough.
  const char* shortName = nullptr;
  // Triggers and waits on the global cooldown (twelve-slot kits).
  bool onGcd = false;
  // HUD icon (assets/ui/abilities/...png), or nullptr for a text tile.
  const char* icon = nullptr;
  // A Tap with a cast time (Zephyr, the first caster): the press starts a
  // cast that fires the ability when it completes, CAST_HASTE_CUT faster per
  // Haste. He stands still while casting; a Stun, a Silence or being thrown
  // stops it, and nothing is spent. 0: instant.
  float castMs = 0.0f;
};
// How much each Haste stack shortens a cast.
constexpr float CAST_HASTE_CUT = 0.1f;

enum class Archetype : uint8_t { Defender, Striker, Winger, Playmaker };
inline constexpr Archetype CREW_ROLES[] = {
    Archetype::Playmaker, Archetype::Striker, Archetype::Winger,
    Archetype::Defender};

const char* archetypeName(Archetype a);

struct KitInfo {
  uint32_t characterId;  // matches CharacterRegistry ids
  const char* name;
  const char* title;
  Archetype archetype;
  float maxHealth;
  float moveSpeed;
  const char* passiveName;
  const char* passiveDescription;
  AbilityInfo abilities[KIT_SLOT_COUNT];
  // Twelve-slot layout (VOLGORE_KIT.md): abilities[] are auto-attack, Q, W,
  // E; extra[slot - 4] holds slots 4-14 (an entry with no name is empty).
  bool twelveSlot = false;
  AbilityInfo extra[11] = {};
  const char* passiveIcon = nullptr;
};

// nullptr when the character has no playable kit yet.
const KitInfo* kitInfo(uint32_t characterId);

// The ability in a slot (any kit layout), or nullptr if the slot is empty.
// The core slot is left to coreAbility().
const AbilityInfo* slotAbility(const KitInfo& kit, int slot);
// Flash (D): a short blink everyone has.
const AbilityInfo& flashAbility();
constexpr float FLASH_DISTANCE = 300.0f;
// The slots a raw InputButtons mask asks for, for this kit's layout. Bit n
// is slot n. On a twelve-slot kit Shift moves Q W E R D F to their second
// row.
uint16_t slotsFromButtons(const KitInfo& kit, uint8_t buttons);

// Fagan's current relic is replicated in the player's resource field.
enum class FaganRelic : uint8_t { None, TimeCrystal, Horn, LivingMetal };

// Active combat role. Lobby slots use KitInfo::archetype.
Archetype combatArchetype(const KitInfo& kit, uint8_t resource);
// Par score for a role (Tuning::ROLE_PAR) and a score against it, in
// percent (100 = par). Unknown characters rate against the mean par.
float rolePar(Archetype role);
int ratingPercent(Archetype role, int score);
int ratingPercent(uint32_t characterId, uint8_t resource, int score);
bool canAutoAttackAllies(uint32_t characterId, uint8_t resource);

// The enemy questions (F, #91): each asks one archetype to answer it.
// MatchDirector mixes them into raids and stray packs (F6, #119).
struct QuestionDef {
  EnemyKind kind;
  Archetype answeredBy;
  bool inStrays;   // false: ship raids only
  int firstRound;  // not before this round
  // It only ever walks on the ship, so it has no place in the boss fight,
  // where the ship cannot be attacked (it would stand still).
  bool marchesOnShip = false;
};
// The Behemoth waits for round 2: in round 1 the hull is a wreck (525)
// and the crew is out exploring, so one Behemoth ended matches alone.
// From round 2 it also joins stray packs (2026-11-30, a human's call), so
// the Defender's question is not raid-only: it still marches on the hull,
// just from out in the field, which gives the crew a longer walk to block.
// The next questions (H4, #126): the Bruiser hits too hard for a round-1
// crew, so it waits for round 2 like the Behemoth. The Burner is Magnarok's
// twist; displacement (a Playmaker's throw) is its best answer.
constexpr QuestionDef QUESTIONS[] = {
    {EnemyKind::VenoxaridBehemoth, Archetype::Defender, true, 2, true},
    {EnemyKind::VenoxaridChanneler, Archetype::Playmaker, true, 1},
    {EnemyKind::VenoxaridJuggernaut, Archetype::Striker, true, 1},
    {EnemyKind::VenoxaridDiver, Archetype::Playmaker, true, 2},
    {EnemyKind::VenoxaridWarden, Archetype::Winger, true, 1},
    {EnemyKind::VenoxaridBruiser, Archetype::Defender, true, 2},
    {EnemyKind::VenoxaridHexTotem, Archetype::Winger, true, 1},
    {EnemyKind::MagnarokBurner, Archetype::Playmaker, true, 1},
};
constexpr int QUESTION_COUNT = sizeof(QUESTIONS) / sizeof(QUESTIONS[0]);
// The table entry for a kind, or null if it is not a question.
inline const QuestionDef* questionFor(EnemyKind kind) {
  for (const QuestionDef& q : QUESTIONS) {
    if (q.kind == kind) return &q;
  }
  return nullptr;
}
bool isPlayable(uint32_t characterId);
// On the current roster: the heroes rebuilt as twelve-button kits. Only
// these can be picked on the select screen or fill a CPU crew slot
// (MatchDirector::fillCrew leaves MILES and Judas to players); the rest keep
// their kits for tests and the sim, and come back as they are redesigned
// (DECISIONS.md, 2026-12-06).
bool isOnRoster(uint32_t characterId);
// The role a hero fills in a crew: their seat, who can join them, which CPU
// heroes come along, and the name and colour of the role on screen. Their
// kit's archetype, except while a hero has been given a new role and still
// plays with an old kit (Nolan). What a hero does in a fight (setups, armour,
// suit nodes, par score) follows the kit: KitInfo::archetype.
Archetype crewRole(const KitInfo& kit);
// The same for a hero in a match, following the relic Fagan holds.
Archetype shownRole(const KitInfo& kit, uint8_t resource);
// The kit is a stand-in until the hero's own is designed: the menus say so
// instead of listing its moves.
bool kitInTheWorks(uint32_t characterId);
std::vector<uint32_t> charactersForRole(Archetype role);  // by crewRole
// How far the character's auto-attack (slot 0, League-style: locked on a
// target and repeated until cancelled) reaches, from their centre to the
// target's edge. 0: the character's LMB is not an auto-attack yet (Nyx keeps
// her cursor-aimed LMB until her design, issue #101, is settled).
// docs/design/DECISIONS.md, 2026-11-28; specs/autoattack-presidente-kade.md.
// `resource` is the hero's kit meter (Player::resource, mirrored to the
// client), for kits whose reach depends on what they are doing: El
// Presidente grabs at arm's length empty-handed and throws from range while
// holding a foe (resource 255).
float attackRange(uint32_t characterId, uint8_t resource = 0);
// Volgore's Reach for his abilities (not his auto): grows with his pain.
float volgoreReach(uint8_t resource);
// How far his Chain Drag reaches.
float volgoreDragRange(uint8_t resource);
inline bool hasAutoAttack(uint32_t characterId) {
  return attackRange(characterId) > 0.0f;
}
// A swing reaches along the ground, like the shape it hits with (Ground.h).
// A thrown or fired auto flies as far up the screen as across it.
inline bool swingsOnGround(uint32_t characterId, uint8_t resource = 0) {
  return attackRange(characterId, resource) < 200.0f;
}
// From (x, y) to the near side of a body, as this hero's auto measures it.
inline float attackGap(uint32_t characterId, uint8_t resource, float x, float y,
                       float bodyX, float bodyY, float body) {
  return swingsOnGround(characterId, resource)
             ? Ground::gap(x, y, bodyX, bodyY, body)
             : std::hypot(bodyX - x, bodyY - y) - body;
}
// Attack-move is a cast for this hero right now (its LMB press goes to
// Kit::primaryPress with the clicked point as the aim) instead of a walk:
// Kade sets a mirror there; El Presidente, holding a foe, throws it there.
bool attackMoveCasts(uint32_t characterId, uint8_t resource);
// A move the HUD shows in place of a slot's own while a hero is in another
// form. nullptr: the slot's own.
const AbilityInfo* alternateAbility(uint32_t characterId, int slot,
                                    uint8_t resource);
// Zephyr's forms, read from his kitMode: Rising Gale is Thunderbolt at full
// Static, and Calm shows Storm Front while the window is open.
const AbilityInfo* zephyrAlternate(int slot, uint8_t kitMode);
// The icon MILES' slot shows instead of its own, or nullptr: F runs ddos
// while breach cools down, except during Lock In, which has no cooldowns.
const char* milesSlotIcon(int slot, float cooldownMs, uint8_t kitMode);

// What a player reads about one of Valthor's ten spells (1 to
// Tuning::VALTHOR_SPELLS, a Tuning::ValthorSpell).
struct ValthorSpellText {
  const char* name;
  const char* shortName;
  const char* description;
};
ValthorSpellText valthorSpellText(int spell);

// Character ids used by code (CharacterRegistry is the source of truth).
namespace CharacterId {
constexpr uint32_t Eliana = 1;
constexpr uint32_t Fagan = 2;
constexpr uint32_t Gravon = 3;
constexpr uint32_t Isaac = 4;
constexpr uint32_t Jeff = 5;
constexpr uint32_t Kade = 6;
constexpr uint32_t Lilith = 7;
constexpr uint32_t Miles = 8;
constexpr uint32_t Mina = 9;
constexpr uint32_t Mordryn = 10;
constexpr uint32_t Namora = 11;
constexpr uint32_t Nolan = 12;
constexpr uint32_t Nyx = 13;
constexpr uint32_t Presidente = 14;
constexpr uint32_t Stitches = 15;
constexpr uint32_t Suds = 16;
constexpr uint32_t Valthor = 17;
constexpr uint32_t Volgore = 18;
constexpr uint32_t Wade = 19;
constexpr uint32_t Zephyr = 20;
constexpr uint32_t Judas = 21;
}  // namespace CharacterId

// Nyx's mirrored state (Player::kitMode): the swarm in the low nibble, Nyx
// herself in the high nibble. kitX/kitY is the swarm, propX/propY the CRT.
namespace NyxMode {
// Swarm (kitMode & 0x0F)
constexpr uint8_t SwarmHome = 0;     // with Nyx, around her body
constexpr uint8_t SwarmFlying = 1;   // on its way somewhere
constexpr uint8_t SwarmParked = 2;   // hanging at a point
constexpr uint8_t SwarmOnEnemy = 3;  // attached: the foe is Silenced
constexpr uint8_t SwarmOnAlly = 4;   // attached: the ally is Focused
constexpr uint8_t SwarmReturning = 5;
// Nyx (kitMode >> 4)
constexpr uint8_t Body = 0;       // walking, the CRT on her shoulder
constexpr uint8_t Dropping = 1;   // setting the CRT down, about to dissolve
constexpr uint8_t Flying = 2;     // a cloud, on the way to her target
constexpr uint8_t OnEnemy = 3;    // a cloud riding a foe
constexpr uint8_t OnAlly = 4;     // a cloud riding an ally
constexpr uint8_t Homing = 5;     // a cloud, streaming back to the CRT
constexpr uint8_t Reforming = 6;  // body again, lifting the CRT
inline uint8_t swarm(uint8_t mode) { return mode & 0x0F; }
inline uint8_t self(uint8_t mode) { return mode >> 4; }
inline uint8_t pack(uint8_t swarm, uint8_t self) {
  return static_cast<uint8_t>((self << 4) | (swarm & 0x0F));
}
}  // namespace NyxMode

// Kade's mirrored state (Player::kitMode). His mirrors are zones of
// variant KadeMode::MirrorZone owned by him; the barrier joins them in the
// order they were set down (oldest to newest).
// El Presidente's mirrored state (Player::kitMode): what clients need to
// pose him and his foe.
namespace PresidenteMode {
constexpr uint8_t Running = 0x01;   // Pesado: running
constexpr uint8_t Carrying = 0x02;  // carrying a foe (the run's spear carry)
}  // namespace PresidenteMode

namespace KadeMode {
// Player::castVariant of an auto-attack that leaps (clients: the leap clip).
constexpr uint8_t LeapShot = 1;
constexpr uint8_t Ready = 0;
constexpr uint8_t Releasing = 1;   // Full Release: the beam is running
constexpr uint8_t Spent = 2;       // after it: hunched, recovering
constexpr uint8_t MirrorZone = 3;  // Zone variant for a mirror
constexpr int MAX_MIRRORS = 3;
// Refraction Wall is charge based: one charge per mirror, MAX_MIRRORS of
// them, each recharging in turn. Mirrored in Player::resource as
// charges * 64 + the next charge's progress (0-63).
constexpr float CHARGE_MS = 12000.0f;
inline int charges(uint8_t resource) { return resource / 64; }
inline float rechargeProgress(uint8_t resource) {
  return static_cast<float>(resource % 64) / 63.0f;
}
// Refraction Wall is held: the press pins the mirror at the target, and the
// cursor's direction from that point turns its glass (8 ways, as the sprite
// has). With the cursor on the pin the glass faces on, away from Kade.
// Whatever strikes a mirror leaves it straight out of the glass.
constexpr float AIM_DEADZONE = 24.0f;
inline void mirrorFacing(float pinX, float pinY, float aimX, float aimY,
                         float kadeX, float kadeY, float& dirX, float& dirY) {
  float dx = aimX - pinX, dy = aimY - pinY;
  if (dx * dx + dy * dy < AIM_DEADZONE * AIM_DEADZONE) {
    dx = pinX - kadeX;
    dy = pinY - kadeY;
  }
  if (dx * dx + dy * dy < 1.0e-4f) {
    dx = 0.0f;
    dy = 1.0f;
  }
  const float step = 0.78539816f;  // 45 degrees
  float a = std::round(std::atan2(dy, dx) / step) * step;
  dirX = std::cos(a);
  dirY = std::sin(a);
}

// A point a shot can pass through (one of Kade's mirrors).
struct ChainPoint {
  float x, y;
};

// Kade's shots ricochet through his mirrors on their own. The fewest-hop
// chain from (sx, sy) through `mirrors` to a target at (tx, ty) of radius
// `targetRadius`, every hop at most `reach` long (the last one to the
// target's edge). From a mirror the reach lies on the ground, as its ring is
// drawn. Fills `path` with mirror indices, in order. False if no
// chain gets there. The server (range and the shot) and the client (when to
// stop walking, the hover preview) both use this, so they agree.
inline bool mirrorChain(float sx, float sy, float tx, float ty,
                        float targetRadius,
                        const std::vector<ChainPoint>& mirrors, float reach,
                        std::vector<int>& path) {
  path.clear();
  const int n = static_cast<int>(mirrors.size());
  // Breadth first: from him to the mirrors he reaches, mirror to mirror.
  std::vector<int> from(n, -2);  // -2 unseen, -1 reached from him
  std::vector<int> queue;
  for (int i = 0; i < n; i++) {
    if (std::hypot(mirrors[i].x - sx, mirrors[i].y - sy) <= reach) {
      from[i] = -1;
      queue.push_back(i);
    }
  }
  for (size_t q = 0; q < queue.size(); q++) {
    int i = queue[q];
    if (Ground::inCircle(mirrors[i].x, mirrors[i].y, reach, tx, ty,
                         targetRadius)) {
      for (int at = i; at >= 0; at = from[at]) path.push_back(at);
      std::reverse(path.begin(), path.end());
      return true;
    }
    for (int j = 0; j < n; j++) {
      if (from[j] != -2) continue;
      if (Ground::dist(mirrors[i].x, mirrors[i].y, mirrors[j].x,
                       mirrors[j].y) <= reach) {
        from[j] = i;
        queue.push_back(j);
      }
    }
  }
  return false;
}
}  // namespace KadeMode

// Jeff's mirrored state (G3F-0427, the Recycler Bot). Player::kitMode holds
// the bits below; Player::resource is the beam's heat (0-255). Biomass left
// by slain enemies lies on the floor as zones of variant BiomassZone until
// a Jeff vacuums it up or it rots.
namespace JeffMode {
constexpr uint8_t TreadsBit = 0x01;    // They See Me Rollin': on tank treads
constexpr uint8_t OverheatBit = 0x02;  // Thermal Disassembly is venting
constexpr uint8_t BiomassZone = 4;     // Zone variant: a pile of biomass
constexpr int MAX_RESONANCE = 10;
// Acquire Biomass: the vacuum's reach grows with how long RMB was held.
constexpr float HARVEST_RADIUS_MIN = 90.0f;
constexpr float HARVEST_RADIUS_MAX = 280.0f;
inline float harvestRadius(float charge) {
  charge = charge < 0.0f ? 0.0f : (charge > 1.0f ? 1.0f : charge);
  return HARVEST_RADIUS_MIN +
         (HARVEST_RADIUS_MAX - HARVEST_RADIUS_MIN) * charge;
}
inline bool treads(uint8_t mode) { return (mode & TreadsBit) != 0; }
inline bool overheated(uint8_t mode) { return (mode & OverheatBit) != 0; }
}  // namespace JeffMode

// Gravon's mirrored state (Player::kitMode). The player is the blade: while
// the host stands they are one; when he falls the player *is* the blade, on
// the floor or on an ally's back. propX/propY is where the host fell, and
// kitX holds the carrier's player id.
namespace GravonMode {
// Form (kitMode & 0x0F)
constexpr uint8_t Host = 0;        // the man, blade in hand
constexpr uint8_t Exposed = 1;     // the blade alone on the floor: can be hit
constexpr uint8_t Carried = 2;     // the blade on an ally's back: safe
constexpr uint8_t FuryBit = 0x10;  // Fury of the Blade is running
constexpr uint8_t ChargedBit = 0x20;  // Ravager's Edge is at full charge
constexpr uint8_t DrawnBit = 0x40;    // the blade is out (else on his back)
inline uint8_t form(uint8_t mode) { return mode & 0x0F; }
}  // namespace GravonMode

// MILES' kitMode bits (docs/design/miles-kit.md). Also mirrored: Flow State
// in resource, ms left of Lock In in kitX, ms until restore is back in kitY.
namespace MilesMode {
constexpr uint8_t TypingBit = 0x01;  // the terminal is open
constexpr uint8_t LockInBit = 0x02;
constexpr uint8_t FizzledBit = 0x04;  // this line has a typo behind it
}  // namespace MilesMode

// Gravon's ability forms (Player::castVariant, sent with AbilityCast).
namespace GravonForm {
// slot 0, Titan's Slash
constexpr uint8_t SlashForehand = 0;  // two hands, right to left
constexpr uint8_t SlashBackhand = 1;  // two hands, left to right
constexpr uint8_t SlashHeave = 2;     // off his back, one hand, backhand
constexpr uint8_t SlashHeaveRun = 3;  // up from the drag, one hand, forehand
constexpr uint8_t RavagerFull = 1;    // slot 1: the fully charged slam
constexpr uint8_t RushStab = 1;       // slot 3: the second beat, the thrust
}  // namespace GravonForm

// Wade's ability forms (docs/design/wade-kit.md). The server picks one per
// cast (Player::castVariant) and sends it with the AbilityCast event; the
// client maps it to a clip. Boxing numbers: 1 jab, 2 cross, 3 hook.
namespace WadeForm {
constexpr uint8_t Jab = 0;       // Q, the 1
constexpr uint8_t Cross = 1;     // W, the 2
constexpr uint8_t LeadHook = 2;  // E, the 3 (hooks alternate hands)
constexpr uint8_t RearHook = 3;
constexpr uint8_t BodyJab = 4;        // Shift-Q
constexpr uint8_t BodyCross = 5;      // Shift-W
constexpr uint8_t LiverShot = 6;      // Shift-E
constexpr uint8_t Uppercut = 7;       // F, the Power Shot
constexpr uint8_t Paw = 8;            // the auto: a pawing jab
constexpr uint8_t Step = 9;           // D, Footwork
constexpr uint8_t Slip = 10;          // Shift-D
constexpr uint8_t Sit = 11;           // Shift-F, onto the stool
constexpr uint8_t Guard = 12;         // Shift-R held
constexpr uint8_t GuardRelease = 13;  // Shift-R let go: the counter
constexpr uint8_t FinalRound = 14;    // R
constexpr uint8_t PickCall = 15;      // Q/W/E on the stool: take a call
constexpr uint8_t KoNod = 16;         // the knockout flourish
constexpr uint8_t Rise = 17;          // up off the canvas
}  // namespace WadeForm
// How long a punch holds him: the GCD it starts and the time its clip takes.
// 0 for the forms that are not pressed punches.
float wadePunchMs(uint8_t form, bool finalRound);
// When its fist lands, from the press: 0 for what isn't a punch.
float wadeContactMs(uint8_t form, bool finalRound);
// How long a Liver Shot stops him while `marks` Worn Down load into his fist.
// 0: nothing to load, just the usual hitstop.
float wadeLiverHoldMs(int marks, bool finalRound);

// What an effect event from Wade's kit marks (GameEventPacket::extraId on a
// Ring, Burst or Cone he owns), so the client can draw the moment itself.
enum class WadeMoment : uint8_t {
  None = 0,
  Counter,     // the punch that used up a slipped hit
  Slipped,     // a hit went through where he was
  Called,      // the corner's combo completed
  PowerReady,  // a proc for the Power Shot
  LiverReady,  // a proc for the Liver Shot
  Slip,
  Sit,
  PickCall,
  Bell,
  FinalRound,
  Down,
  Rise,
  GuardRelease,
  PowerWindup,
  LiverLoad,    // a Liver Shot pressed; its radius is the marks it loads
  LiverCone,    // a Liver Shot's blast: the cone it hits in, exactly
  LiverConeHit  // one enemy the cone hit; its radius is how far out
};

// The same for Volgore, on a Burst or Cone he owns.
enum class VolgoreMoment : uint8_t {
  None = 0,
  Rip,        // Blood Price's swing: `value` its reach, `value2` its arc
  Drag,       // Chain Drag thrown: the cone the hooks bite in
  RedPress,   // Into the Red pressed
  RedSave,    // a killing blow refused
  RedFilled,  // the red bar filled: he lives
  Gore,       // hooks in, then torn apart: `value` reach, `value2` arc
};

// The Big One's cast variants (0: dropped at her feet): set off from clear of
// it, and set off with a backflip out of its blast.
constexpr uint8_t MINA_CAST_BIG_OFF = 1;
constexpr uint8_t MINA_CAST_BIG_FLIP = 2;

// The same for Mina, on a Burst she owns: `value` is the radius it really
// has, `value2` the Heat it spent, and (x2, y2) where it came from.
enum class MinaMoment : uint8_t {
  None = 0,
  Head,       // her ball on a head (value: 1 when it can gain Heat)
  BigHead,    // the Big One on a head
  RecallHit,  // Call for It, on the way back
  Perfect,    // a Perfect Kick, from the press
  Called,     // a ball heard Call for It
  Mini,       // a mini ball, sticky bomb or mine
  Marked,     // Mark Your Man
  Paid,       // the mark died
  Placed,     // Leave It: her ball armed on the floor
  BigDrop,    // the Big One lands at her feet
  Strike,     // Penalty; value2 1 when it executes
  Zone,       // In the Zone
  Hit,        // one enemy a Detonate caught
  BigHit,     // one enemy the Big One caught
  Execute,    // one enemy a primed blast executes
  Detonate,
  BigFuse,  // the Big One is about to go off here: the world goes dark
  BigOne,
  Golazo,  // a blast at full Heat: its radius is who gets Empowered
  Primed   // Penalty's window on enemy `value2`: `value` ms, 0 once cashed;
           // x2 the enemy's radius
};

// ---------------------------------------------------------------------------
// Infusions
// ---------------------------------------------------------------------------

enum class InfusionTree : uint8_t {
  Offense = 0,
  Defense = 1,
  Mobility = 2,
  Genealogy = 3
};
constexpr int TREE_COUNT = 4;

const char* treeName(InfusionTree t);

struct InfusionText {
  const char* name;
  const char* description;
  // False for effects that are designed but not in the game yet (the HUD
  // says so instead of promising them).
  bool built = true;
};

// ---- Grades (specs/infusion-grades.md) ------------------------------------
// Drops are Raw. Two infusions of one genus and grade combine into one of
// the next grade: Raw (1) -> Refined (2) -> Exalted (3).
constexpr int GRADE_RAW = 1;
constexpr int GRADE_REFINED = 2;
constexpr int GRADE_EXALTED = 3;
constexpr int GRADE_COUNT = 3;
inline bool validGrade(int grade) {
  return grade >= GRADE_RAW && grade <= GRADE_EXALTED;
}
const char* gradeName(int grade);
// How many Raw infusions went into one of this grade (1, 2, 4). The item's
// part stat is multiplied by it, so combining never loses stats.
inline int gradeRawCount(int grade) {
  assert(validGrade(grade));
  return 1 << (grade - 1);
}
// The lowest grade a tree node of this tier takes: tiers 1-2 any, tier 3
// Refined, tier 4 Exalted.
inline int tierMinGrade(int tier) {
  assert(tier >= 1);
  return tier >= 4 ? GRADE_EXALTED : tier == 3 ? GRADE_REFINED : GRADE_RAW;
}

// Core ability granted by the first infusion (activated with E).
const AbilityInfo& coreAbility(Genus g);
// Genus effect granted by slotting an infusion of `g` anywhere in `tree`, at
// `grade`. An infusion gives the effect of its own grade and every grade
// below it. Every further infusion of `g` in the same tree raises the Raw
// effect's level; Refined and Exalted effects have no levels.
const InfusionText& infusionText(Genus g, InfusionTree tree,
                                 int grade = GRADE_RAW);

// ---- Infusion items --------------------------------------------------------
// An infusion is an item: a genus (what it does when slotted) and a body
// part (what it gives on its own, wherever it is slotted). "Venoxarid Talon".
enum class InfusionPart : uint8_t {
  Talon = 0,
  Hide = 1,
  Eye = 2,
  Sinew = 3,
  Crown = 4
};
constexpr int PART_COUNT = 5;

// The Crown (G4, #125, specs/infusion-builds.md "Parts and part grades") is
// a listener, not a stat line: when an enemy within CROWN_RADIUS gets its
// genus status from anyone, the wearer gains the genus buff. Refined
// (Share) also gives the buff to the ally who applied the status; Exalted
// (Throne) radiates the wearer's buff to allies within CROWN_THRONE_RADIUS
// every CROWN_THRONE_PULSE_MS.
EffectType crownStatus(Genus genus);  // Poison, Expose, Slow, Wound
EffectType crownBuff(Genus genus);    // Haste, Sharpened, Fortified, Empowered
// What a `genus` Crown of `grade` does, for tooltips: "When an enemy
// within 300 gets Poison from anyone, you gain Haste. ..."
std::string crownText(Genus genus, int grade);
constexpr float CROWN_RADIUS = 300.0f;
constexpr int CROWN_STACKS_PER_FIRE =
    3;  // one per Crown of that genus, up to 3
// One firing per genus per gate: an area status landing on a pack is one
// event, not one per enemy (the 0.25 s visual budget).
constexpr float CROWN_GATE_MS = 250.0f;
constexpr float CROWN_THRONE_RADIUS = 250.0f;
constexpr float CROWN_THRONE_PULSE_MS = 2000.0f;

// What an infusion output is for. Each archetype scales each trait by its
// maximum for it (specs/infusion-builds.md, "Trait multipliers", #121).
// None: not scaled.
enum class Trait : uint8_t {
  Damage,
  Healing,
  Control,
  Resilience,
  Mobility,
  None
};
constexpr int TRAIT_COUNT = 5;
float traitMultiplier(Archetype archetype, Trait trait);

struct InfusionPartInfo {
  const char* name;
  const char* description;  // the item's own effect, per copy slotted
  float damageBonus;        // fraction of all damage dealt
  float maxHealthBonus;     // flat
  float rechargeBonus;      // fraction faster ability recharge
  float speedBonus;         // fraction of move speed
  Trait trait;
};
const InfusionPartInfo& partInfo(InfusionPart part);
// How much of a part's effect `characterId` gets (1 without a kit).
float partMultiplier(InfusionPart part, uint32_t characterId);
// The part's effect per copy as `characterId` gets it: "+7.5% damage
// (Striker x1.25)". Without a kit, the unscaled description.
std::string partDescription(InfusionPart part, uint32_t characterId);
// Every text key the tables above use (assets/text/en.txt), for
// tests/test_text.cpp.
std::vector<std::string> textKeys();

// ---- Suit layout ------------------------------------------------------------
// The suit is the core plus four trees. Each tree is rows of nodes (tiers):
// a node at tier N can be filled once the tree has a node at tier N-1 (tier 1
// needs the core), and only one node per tier per tree can be filled, so each
// tier past the first is a multiple choice. Every node carries a talent, on
// top of the genus effect of the infusion slotted into it.
//
// The whole layout is the SUIT_NODES table in ArenaData.cpp. To grow the
// suit, add rows (depth) or options to a row (width) there and a matching
// Talent below; nothing else assumes the shape.
enum class Talent : uint8_t {
  // Offense
  KillerInstinct,
  OpeningStrike,
  Relentless,
  Affliction,
  Executioner,
  Bloodlust,
  FocusFire,
  // Defense
  Plating,
  SecondWind,
  Regrowth,
  Guardian,
  Thorns,
  LastStand,
  ShareTheLoad,
  // Mobility
  LightFrame,
  QuickRecovery,
  Slipstream,
  HitAndRun,
  Tailwind,
  Blitz,
  EscapeArtist,
  // Genealogy
  Bloodline,
  Purebred,
  HybridVigor,
  Overcharge,
  SharedGift,
  ApexMutation,
  FeedbackLoop,
  // Signature talents (G5, #127; specs/infusion-builds.md, "Signature
  // talents"): a third tier-3 option in every tree that only one archetype
  // sees. Playmaker
  Setup,
  CrowdShield,
  Gather,
  Lockdown,
  // Winger
  Conduit,
  Purifier,
  Arrival,
  Lifeblood,
  // Defender
  Retribution,
  LightningRod,
  Anchor,
  Bastion,
  // Striker
  Overkill,
  Overclock,
  Momentum,
  Opportunist,
  Count
};
constexpr int TALENT_COUNT = static_cast<int>(Talent::Count);
// Room for the suit to grow without touching save or network layouts.
constexpr int MAX_SUIT_NODES = 64;
static_assert(TALENT_COUNT <= MAX_SUIT_NODES, "suit outgrew MAX_SUIT_NODES");
// Node index used for the core in slot requests.
constexpr uint8_t CORE_NODE = 255;
// "No archetype": a general suit node, or a hero without a kit.
constexpr int8_t ANY_ARCHETYPE = -1;

struct SuitNode {
  InfusionTree tree;
  uint8_t tier;  // 1-based
  Talent talent;
  const char* name;
  const char* description;
  // A signature node belongs to one archetype (Arena::Archetype as an
  // int); ANY_ARCHETYPE for the general nodes everyone sees.
  int8_t archetype = ANY_ARCHETYPE;
};
int suitNodeCount();
// Whether a hero of `archetype` (Arena::Archetype as an int, or
// ANY_ARCHETYPE for a hero without a kit) sees and can fill `node`: every
// general node, and only their own archetype's signature nodes.
bool nodeOpenTo(int node, int archetype);
// The archetype a character's suit is built for (its kit's), or
// ANY_ARCHETYPE without a kit.
int suitArchetype(uint32_t characterId);
// Nodes are indexed by talent: suitNode(i).talent == Talent(i).
const SuitNode& suitNode(int index);
// Number of tiers in a tree (the deepest node's tier).
int treeTierCount(InfusionTree tree);

// Where a node stands for a suit whose nodes hold `nodeGenus` (indexed like
// suitNode, Genus::None = empty). Shared by the server rules and the HUD.
enum class NodeState : uint8_t {
  Locked,  // the tier above (or the core) is not filled yet
  Open,    // can take an infusion now
  Filled,
  Closed,  // another option in this tier was chosen
  Later,   // its tier opens in a later round (suitTierCap)
  Capped   // tier 3, but the suit already holds suitTier3Cap() of them
};
// The deepest tree tier that can be filled this far into the match: two
// tiers on the first night, a third from the second, all four from the
// third. Depth is paced by the match, so a lucky first round goes wide
// across trees instead of finishing one (round 0 = no match: no cap).
constexpr int SUIT_TIER_CAP[] = {4, 2, 3, 4};
inline int suitTierCap(int round) {
  if (round <= 0) return SUIT_TIER_CAP[0];
  return SUIT_TIER_CAP[round >= 3 ? 3 : round];
}
// Breadth (G5 follow-up, #127): a suit holds at most this many tier-3
// talents (0 = no limit). A deep build takes two, its deep tree's and its
// shallow tree's, so the limit only bites a suit that goes wide: four
// trees to tier 3 bought four tier-3 talents for the infusions a deep build
// spends on one tier 3, one tier 4 and its capstone. Infusions never come
// back out, so choosing which trees get a tier 3 is a real commitment.
constexpr int SUIT_TIER3_CAP = 2;
// The limit in force: SUIT_TIER3_CAP, unless ArenaSim's --tier3-cap set
// another for a comparison run.
int suitTier3Cap();
void setSuitTier3Cap(int cap);  // ArenaSim only
// Tier-3 nodes filled in a suit whose nodes hold `nodeGenus`.
int filledTier3(const Genus* nodeGenus);
NodeState nodeState(const Genus* nodeGenus, bool coreFilled, int node,
                    int maxTier = 4);

// ---- Lock-outs (specs/infusion-grades.md, "Lock-out rules") ----------------
// A suit as the grade rules see it: the core and every node, genus and
// grade (grade is ignored where the genus is None).
struct SuitSlots {
  Genus core = Genus::None;
  int coreGrade = GRADE_RAW;
  const Genus* nodeGenus = nullptr;    // indexed like suitNode
  const uint8_t* nodeGrade = nullptr;  // indexed like suitNode
  // Whose suit: signature nodes of other archetypes never open
  // (suitArchetype; ANY_ARCHETYPE = no kit, general nodes only).
  int archetype = ANY_ARCHETYPE;
};
// The genus a tree is attuned to: that of the Refined-or-better infusion
// in it (Genus::None until one is slotted). An attuned tree only takes its
// genus.
Genus treeAttunement(const SuitSlots& suit, InfusionTree tree);
// The genus of the Exalted infusion slotted anywhere in the suit (the
// player's Ascendant genus), or Genus::None. Only one genus can ever be
// Exalted in a suit.
Genus ascendedGenus(const SuitSlots& suit);

// Why an item cannot go into a node now (None = it can).
enum class SlotBlock : uint8_t {
  None,
  NodeNotOpen,  // nodeState is not Open (or the core is taken)
  GradeTooLow,  // the node's tier needs a higher grade
  Attuned,      // the tree is attuned to another genus
  Ascended,     // an Exalted of another genus when already Ascendant
};
SlotBlock slotBlock(const SuitSlots& suit, int node, Genus genus, int grade,
                    int maxTier = 4);
// Whether two `grade` infusions of `genus` may combine into the next grade
// for a suit whose Ascendant genus is `ascended`.
bool canCombine(Genus ascended, Genus genus, int grade);

// World item ids used for arena pickups (reuses ItemSpawned/ItemPickedUp).
// An infusion's id carries its genus and part: 1000 + genus * 16 + part.
namespace PickupId {
constexpr uint32_t InfusionBase = 1000;
constexpr uint32_t Medkit = 2001;
// Scrap is a count: a pickup's id carries how much is in the pile,
// ScrapBase + amount (1 .. SCRAP_PICKUP_MAX).
constexpr uint32_t ScrapBase = 2100;
// Decorative world items use the same spawn and removal messages as loot.
constexpr uint32_t GrandmaBagA = 2400;
constexpr uint32_t GrandmaBagB = 2401;
constexpr uint32_t KidLollipop = 2402;
constexpr uint32_t BusinessmanBriefcase = 2403;
constexpr uint32_t BusinessmanPhone = 2404;
inline bool isCivilianProp(uint32_t id) {
  return id >= GrandmaBagA && id <= BusinessmanPhone;
}
constexpr int SCRAP_PICKUP_MAX = 255;
inline uint32_t scrap(int amount) {
  assert(amount >= 1 && amount <= SCRAP_PICKUP_MAX);
  return ScrapBase + static_cast<uint32_t>(amount);
}
inline bool isScrap(uint32_t id) {
  return id > ScrapBase &&
         id <= ScrapBase + static_cast<uint32_t>(SCRAP_PICKUP_MAX);
}
inline int scrapAmount(uint32_t id) {
  assert(isScrap(id));
  return static_cast<int>(id - ScrapBase);
}
inline uint32_t infusion(Genus genus, InfusionPart part) {
  return InfusionBase + static_cast<uint32_t>(genus) * 16u +
         static_cast<uint32_t>(part);
}
inline bool isInfusion(uint32_t id) {
  if (id < InfusionBase + 16u || id >= InfusionBase + 16u * (GENUS_COUNT + 1)) {
    return false;
  }
  return (id - InfusionBase) % 16u < static_cast<uint32_t>(PART_COUNT);
}
inline Genus infusionGenus(uint32_t id) {
  return static_cast<Genus>((id - InfusionBase) / 16u);
}
inline InfusionPart infusionPart(uint32_t id) {
  return static_cast<InfusionPart>((id - InfusionBase) % 16u);
}
}  // namespace PickupId

// ---------------------------------------------------------------------------
// Match tuning
// ---------------------------------------------------------------------------

enum class MatchPhase : uint8_t {
  Lobby = 0,         // waiting for players to pick characters
  Round = 1,         // out in the field, zone shrinking
  Intermission = 2,  // back at the ship: slot infusions, ready up
  BossFight = 3,     // final round
  Victory = 4,
  Defeat = 5,
  Intro = 6  // the crash: a cutscene, then the crew gets up (ArenaIntro.cpp)
};

// The crash intro's timeline, seconds from the start of MatchPhase::Intro.
// The soundtrack (tools/cutscene/make_intro_audio.py) is cut to these times.
namespace Intro {
constexpr float LENGTH = 16.8f;       // control at the end; no count-in
constexpr float FADE_UP = 3.5f;       // the planet fades up out of black
constexpr float SHIP_ENTER = 7.0f;    // the ship bursts past the camera
constexpr float SHIP_PASS = 7.1f;     // loudest, the Doppler drop
constexpr float SHIP_IMPACT = 12.5f;  // it reaches the planet
constexpr float CRASH = 12.7f;        // cut to black, the crash
constexpr float FADE_START = 13.3f;   // the world fades in
constexpr float FADE_END = 16.0f;
constexpr float GETUP_START = 13.9f;  // the crew stands up from the wreck
constexpr float GETUP_END = 16.0f;
// Skipping jumps here (the fade-in): nobody misses getting up.
constexpr float SKIP_TO = FADE_START;
}  // namespace Intro

namespace Tuning {
// Isaac's Lifeline: how far a bond reaches (Isaac to an ally, or to the
// nearest face of a rock). The client rims rocks in reach.
constexpr float LIFELINE_RANGE = 520.0f;
constexpr int ROUND_COUNT = 3;  // regular rounds before the boss
constexpr float ROUND_SECONDS[ROUND_COUNT] = {150.0f, 165.0f, 180.0f};
// A round's reach around the ship: where raids march in from and where
// stray packs may spawn. It is not a wall: there is no Blue Zone in a round
// (the crew roams the whole planet and camps where night finds them).
constexpr float ZONE_START_RADIUS[ROUND_COUNT] = {2000.0f, 2500.0f, 2900.0f};
// The finale only: the boss arena's shield, deadly outside.
constexpr float ZONE_DAMAGE_PER_SECOND = 0.05f;  // fraction of max health
constexpr float BOSS_ZONE_RADIUS = 1425.0f;      // on the ground
// Juggernaut (issue #111): a Striker's hits cut its hide in full; anyone
// else's glance off for this share of the damage unless it is staggered
// (stunned, grappled or in the air). Once nobody has hit it for
// REGEN_DELAY it heals this share of its health a second.
constexpr float JUGGERNAUT_ARMOUR = 0.15f;
constexpr float JUGGERNAUT_REGEN_DELAY_MS = 1000.0f;
constexpr float JUGGERNAUT_REGEN_PER_SECOND = 0.06f;
// Behemoth (issue #109): it stops while a hero stands within BLOCK_SLACK of
// its front and smashes them. Held for HOLD_TO_BRACE (windups count) it is
// Braced for BRACED_MS: no attacks, and it takes BRACED_DAMAGE_TAKEN times
// damage. Its smashes on the ship hit SHIP_DAMAGE times as hard.
constexpr float BEHEMOTH_BLOCK_SLACK = 14.0f;
constexpr float BEHEMOTH_HOLD_TO_BRACE_MS = 3000.0f;
constexpr float BEHEMOTH_BRACED_MS = 3000.0f;
constexpr float BEHEMOTH_BRACED_DAMAGE_TAKEN = 3.0f;
constexpr float BEHEMOTH_SHIP_DAMAGE = 3.0f;
// Its smash flattens (stuns) a hero for this long unless they stand firm:
// a Defender, or anyone with Guard, Fortified or Berserk. A flattened hero
// does not hold it.
constexpr float BEHEMOTH_FLATTEN_MS = 1200.0f;
// Channeler (issue #110): once its pack (enemies within PACK_RADIUS) is in
// a fight, it walks to a spot PLANT_BEHIND px behind the pack (at most
// PLANT_MAX_MS) and channels for CHANNEL_MS. Any control or displacement
// (stun, knockback, knock-up, grab, confusion, or an enemy knocked into
// it) interrupts it; it tries again after RETRY_MS. A finished rally heals
// the pack to full and gives it Berserk, Empowered x RALLY_EMPOWER and
// Haste x RALLY_HASTE for RALLY_MS, then waits COOLDOWN_MS. Two Channelers
// never start within STAGGER_MS of each other, so a crew can rotate
// interrupts.
constexpr float CHANNELER_PACK_RADIUS = 380.0f;
constexpr float CHANNELER_ENGAGE_RANGE = 520.0f;  // a hero this near the pack
constexpr float CHANNELER_PLANT_BEHIND = 110.0f;
constexpr float CHANNELER_PLANT_MAX_MS = 2500.0f;
constexpr float CHANNELER_CHANNEL_MS = 3000.0f;
constexpr float CHANNELER_RETRY_MS = 3500.0f;
constexpr float CHANNELER_COOLDOWN_MS = 9000.0f;
constexpr float CHANNELER_FIRST_CAST_MS = 1500.0f;  // after it first engages
constexpr float CHANNELER_STAGGER_MS = 2500.0f;
constexpr float CHANNELER_RALLY_MS = 8000.0f;
constexpr int CHANNELER_RALLY_EMPOWER = 5;  // the most it stacks: +75%
constexpr int CHANNELER_RALLY_HASTE = 1;
constexpr float CHANNELER_INTERRUPTED_MS = 900.0f;  // the stagger it shows
// A shove shorter than this is a hit's nudge, not displacement.
constexpr float CHANNELER_NUDGE_PX = 30.0f;

// The Diver (issue #107). It stalks STALK_RANGE beyond the crew (past a
// hero's 640 px sight), and every STALK_MS (FIRST_MS for the first) picks
// the hero within POUNCE_RANGE who is most alone (or most hurt), marks
// them for TELEGRAPH_MS, leaps (LEAP_MS) and mauls them: LAND_DAMAGE, then
// SHRED_DAMAGE every SHRED_MS until it is caught or they go down.
constexpr float DIVER_STALK_RANGE = 780.0f;
constexpr float DIVER_POUNCE_RANGE = 1150.0f;
constexpr float DIVER_FIRST_MS = 5000.0f;
constexpr float DIVER_STALK_MS = 7000.0f;
constexpr float DIVER_TELEGRAPH_MS = 1000.0f;
constexpr float DIVER_LEAP_MS = 450.0f;
constexpr float DIVER_LAND_DAMAGE = 20.0f;
constexpr float DIVER_SHRED_MS = 1000.0f;
constexpr float DIVER_SHRED_DAMAGE = 22.0f;
// How long the "CAUGHT" pose shows before it is gone.
constexpr float DIVER_CAUGHT_MS = 900.0f;

// The Warden (issue #108). It drags PRISONERS[round] on chains this long.
// While any is chained it takes CHAINED_DAMAGE_TAKEN of every hit and its
// debuffs move onto a prisoner. A hero's heal that lands on someone within
// FREE_REACH of a chained prisoner frees the nearest one (one per heal):
// it
// drops scrap (and maybe an infusion) and flees for FLEE_MS, then is gone.
constexpr int WARDEN_PRISONERS[3] = {2, 3, 4};
constexpr float WARDEN_CHAIN = 75.0f;
constexpr float WARDEN_CHAINED_DAMAGE_TAKEN = 0.05f;
constexpr float PRISONER_FREE_REACH = 160.0f;
constexpr float PRISONER_FLEE_MS = 2600.0f;
constexpr int PRISONER_SCRAP = 4;
constexpr float PRISONER_INFUSION_CHANCE = 0.35f;

// The Bruiser (H4, #126): a short, telegraphed haymaker (a cone REACH long
// and CONE_HALF_DEG to each side). Each hit puts WOUND, WEAKENED and
// VULNERABLE stacks on whoever it lands on. Someone who stands firm (a
// Defender, or a hero with Guard, Fortified or Berserk, like the
// Behemoth's smash) takes FIRM_DAMAGE_TAKEN of the hit and only
// FIRM_WOUND, no Weakened or Vulnerable. Picking a target it fixates on
// whoever cannot stand firm: their threat does not count, they all score
// PREY_SCORE (plus nearness), so hitting it harder does not draw it off
// the squishy. Only a hero who stands firm can pull it, with more than
// PREY_SCORE threat or a taunt.
constexpr float BRUISER_REACH = 115.0f;
constexpr float BRUISER_CONE_HALF_DEG = 35.0f;
constexpr int BRUISER_WOUND = 2;
constexpr int BRUISER_WEAKENED = 1;
constexpr int BRUISER_VULNERABLE = 1;
constexpr int BRUISER_FIRM_WOUND = 1;
constexpr float BRUISER_FIRM_DAMAGE_TAKEN = 0.6f;
constexpr float BRUISER_PREY_SCORE = 120.0f;
// Its grab: a haymaker that lands on someone who cannot stand firm grabs
// them (at most once per GRAB_COOLDOWN_MS). They are held, stunned, for
// GRAB_MS under a red ground ring, then slammed for SLAM_MULT times the
// haymaker plus SLAM_WOUND. The hold breaks if the Bruiser is stunned,
// takes GRAB_BREAK_DAMAGE, or a hero who stands firm (a Defender, Guard,
// Fortified, Berserk) gets within GRAB_RESCUE_REACH of it: the Defender's
// answer is to shoulder in.
constexpr float BRUISER_GRAB_MS = 1600.0f;
constexpr float BRUISER_GRAB_COOLDOWN_MS = 7000.0f;
constexpr float BRUISER_SLAM_MULT = 3.0f;
constexpr int BRUISER_SLAM_WOUND = 3;
constexpr float BRUISER_GRAB_BREAK_DAMAGE = 700.0f;
constexpr float BRUISER_GRAB_RESCUE_REACH = 80.0f;

// The Hex totem (H4, #126). It walks in with its pack and, once a hero (or
// the hull) is within PLANT_RANGE, plants itself: a PLANT_MS telegraph
// (a stun or shove stops it), then it never moves again. Every TICK_MS it
// keeps its debuff (Slow, Weakened or Wound, picked at spawn) on every hero
// within FIELD_RADIUS: up to SLOW_STACKS / WEAKENED_STACKS / WOUND_CAP
// stacks, each lasting DEBUFF_MS. A Winger's heal that lands on a hero in
// the field burns it out; a purify on a hero in the field turns it into a
// buff zone (the debuff's opposite, same radius) for BUFF_MS. Damage
// breaks it slowly: it takes DAMAGE_TAKEN of every hit.
constexpr float HEX_PLANT_RANGE = 230.0f;
constexpr float HEX_PLANT_MS = 900.0f;
constexpr float HEX_FIELD_RADIUS = 210.0f;
constexpr float HEX_TICK_MS = 500.0f;
constexpr float HEX_DEBUFF_MS = 1500.0f;
constexpr int HEX_SLOW_STACKS = 2;
constexpr int HEX_WEAKENED_STACKS = 2;
constexpr int HEX_WOUND_CAP = 3;
constexpr float HEX_BUFF_MS = 20000.0f;
constexpr float HEX_DAMAGE_TAKEN = 0.35f;

// The Magnarok Burner (H4, #126). While it burns, every hero within
// AURA_RADIUS take AURA_DAMAGE (scaled like its hits) every AURA_TICK_MS.
// Once its body comes within QUENCH_REACH of open water (the sea or a
// lake: a blocked cell at TerrainGrid::WATER_MAX_LEVEL or lower), it is
// quenched for good: no more fire, it moves at QUENCHED_SPEED and takes
// BRITTLE_DAMAGE_TAKEN of every hit. Enemies cannot step into water, so a
// shove toward the shore, or a crewmate kiting it along the beach, brings
// it to the edge.
constexpr float BURNER_AURA_RADIUS = 120.0f;
constexpr float BURNER_AURA_TICK_MS = 500.0f;
constexpr float BURNER_AURA_DAMAGE = 4.0f;
constexpr float BURNER_QUENCH_REACH = 28.0f;
constexpr float BURNER_QUENCHED_SPEED = 0.75f;
constexpr float BURNER_BRITTLE_DAMAGE_TAKEN = 1.75f;
// CPU Playmakers lead a Burner to water (CrewPilot): how far from the
// Burner they look for a shore, how far behind it they stand to shove it
// there, and how close to that spot counts as in place.
constexpr float BURNER_LURE_SEARCH = 1100.0f;
// A Burner only joins a pack with open water within this reach of where it
// arrives (MatchDirector), so the Playmaker always has an answer.
constexpr float BURNER_WATER_RANGE = 900.0f;
constexpr float BURNER_LURE_STANDOFF = 220.0f;
constexpr float BURNER_LURE_SLACK = 70.0f;
// Threat (issue #106): each enemy keeps a table of threat per hero. Damage
// adds its amount times the hero's threat multiplier (DEFENDER for a
// Defender, times Player::threatBonus); healing adds HEAL_RATE of the
// amount healed to every enemy fighting the healed hero. It halves every
// HALF_LIFE. An enemy fights the top of its table among heroes within its
// aggro range (or THREAT_REACH, once they have threat on it); nearer
// heroes get up to PROXIMITY extra, so with no threat it takes the
// nearest. It switches only to a hero SWITCH times above the current one.
// A taunt puts the taunter TAUNT_MARGIN above the top for its duration. A
// Marked hero counts MARKED_MULT times their threat plus MARKED_FLAT. Ship
// raiders keep to the ship until a hero has RAIDER_PEEL threat on them.
constexpr float THREAT_HALF_LIFE_MS = 6000.0f;
constexpr float THREAT_HEAL_RATE = 0.5f;
// Mythic+ spike: 1.5 -> 4. A Defender holds a pack against a Striker's
// burst without taunting on every cooldown (MPLUS_SPIKE.md).
constexpr float THREAT_DEFENDER = 4.0f;
constexpr float THREAT_SWITCH = 1.1f;
constexpr float THREAT_PROXIMITY = 15.0f;
constexpr float THREAT_REACH = 1200.0f;
constexpr float THREAT_TAUNT_MARGIN = 1.1f;
constexpr float THREAT_MARKED_MULT = 1.5f;
constexpr float THREAT_MARKED_FLAT = 30.0f;
constexpr float THREAT_RAIDER_PEEL = 40.0f;
// Every Defender has a taunt: Suds' Round's On Me! (each brew splash) and
// Volgore's Ferocious Bellow hold the enemies they hit this long.
constexpr float DEFENDER_TAUNT_MS = 3000.0f;

// Setup credit and plays (#120, specs/infusion-builds.md "Playmaker feel").
// Crew damage to an enemy a Playmaker controlled or moved in the last
// SETUP_WINDOW_MS also scores for the Playmaker, at SETUP_CREDIT_SHARE of
// what the damage itself scores (the dealer keeps all of theirs).
// Stitches' Shrug Off adds Wound only while he has fewer than this.
constexpr int STITCHES_SHRUG_OFF_WOUND_CAP = 3;
// Let Me See That moves an ally's Wound onto Stitches only until he has
// this many stacks (the rest stays on the ally), and heals the ally 10 per
// stack moved, at least 20.
// Flesh Wound: Wound never takes Stitches below this much health.
constexpr float FLESH_WOUND_FLOOR_HP = 1.0f;
constexpr int LET_ME_SEE_THAT_WOUND_CAP = 5;
constexpr float LET_ME_SEE_THAT_HEAL_PER_STACK = 10.0f;
constexpr float LET_ME_SEE_THAT_MIN_HEAL = 20.0f;

constexpr float SETUP_WINDOW_MS = 3000.0f;
constexpr float SETUP_CREDIT_SHARE = 1.5f;

// Damage prevented (#127 follow-up, specs/scoring-and-economy.md). Enemy
// damage a hero keeps off a crewmate (their Guard or Fortified soaking it,
// their shield absorbing it, stepping in front of it, taking a share of it,
// cleansing an enemy's Wound or Poison before it ticks) scores for that hero
// at PREVENTED_SHARE of what the same amount of healing scores. Keeping it
// off yourself scores PREVENTED_SELF_SHARE of that (like healing yourself).
// Damage heroes do to themselves or each other never counts.
constexpr float PREVENTED_SHARE = 1.5f;
constexpr float PREVENTED_SELF_SHARE = 0.3f;
// Crowd control credit: while a hero holds an enemy that is in attack range
// of a crewmate (or, for a Slow or Root, close enough to arrive within
// CONTROL_APPROACH_S), the hits it would have landed on them in that time
// are prevented damage, at CONTROL_SHARE of the usual rate. An interrupt
// scores the one cast it stopped. Taunt is credited where the hit lands
// (Prevent::Taunt), never here.
constexpr float CONTROL_SHARE = 1.0f;

// Rating: a hero's score as a percent of what is par for their role
// (Archetype order: Defender, Striker, Winger, Playmaker), so a Winger's
// 15000 and a Playmaker's 30000 can be told apart by how well each did their
// job. Calibrated on the instance run (ArenaSim, all three segments, the
// default crew Volgore/Isaac/Mina/Zephyr on the crew brain, 80 seeds, scoring
// with prevented, crowd control and saves on): par is the role's mean raw
// score scaled so each of the four tops about a quarter of runs by rating.
// With one hero per role this is a per-kit par, not a per-role one (see
// specs/scoring-and-economy.md). Re-measure when scoring or the kits change.
constexpr float ROLE_PAR[4] = {16600.0f, 25900.0f, 20000.0f, 30500.0f};
constexpr float CONTROL_APPROACH_S = 1.5f;
// No one earns more than this from prevention in any PREVENTED_CAP_WINDOW_MS.
constexpr float PREVENTED_CAP_POINTS = 120.0f;
constexpr float PREVENTED_CAP_WINDOW_MS = 5000.0f;
// A save: an enemy hit that would have downed a crewmate without the help
// they got (prevention on that hit, or another hero's healing in the last
// SAVE_WINDOW_MS) scores SAVE_SCORE for whoever helped most. One save per
// crewmate per SAVE_COOLDOWN_MS.
constexpr int SAVE_SCORE = 100;
constexpr float SAVE_WINDOW_MS = 3000.0f;
constexpr float SAVE_COOLDOWN_MS = 10000.0f;
// ...and only when the hit leaves them under this share of their health.
constexpr float SAVE_BELOW_FRACTION = 0.4f;
// A cleanse is credited with at most this long of the debuff's damage: a
// Wound is usually re-applied before it runs its full 6 s.
constexpr float CLEANSE_HORIZON_MS = 3000.0f;
// One ability use that catches PLAY_MIN_CAUGHT or more enemies within
// PLAY_WINDOW_MS is a play: PLAY MADE, with what the crew did to them.
constexpr float PLAY_WINDOW_MS = 3500.0f;
constexpr int PLAY_MIN_CAUGHT = 3;
// Role moments (GameEventKind::RoleMoment). A fight starts when an enemy
// engages after ROLE_QUIET_MS with none engaged. Its opening burst is the
// Striker's, when their damage in the first ROLE_BURST_WINDOW_MS is the
// crew's most; its clean pull is the Defender's, when every engaged enemy
// (ROLE_PULL_MIN or more) is on them within ROLE_PULL_WINDOW_MS.
constexpr float ROLE_QUIET_MS = 3000.0f;
constexpr float ROLE_BURST_WINDOW_MS = 6000.0f;
constexpr float ROLE_BURST_MIN = 300.0f;
constexpr float ROLE_PULL_WINDOW_MS = 6000.0f;
constexpr int ROLE_PULL_MIN = 3;
// Time to read and choose; all-ready skips the wait, AFK cannot extend it.
constexpr float INTERMISSION_SECONDS = 90.0f;  // the night's hard limit

// Camping. Night falls where you are: nobody is teleported home. At the
// ship (inside its safe radius) the crew heals fully, banks scrap, opens
// the suit and builds the ship. A camp in the wild heals less, keeps scrap
// in hand, and the dawn brings an ambush.
constexpr float CAMP_SHARE_RADIUS = 500.0f;  // crewmates this close share camp
constexpr float CAMP_HEAL_FRACTION = 0.40f;  // of max health, alone
// A field station (issue #45): a crewmate camped in the wild spends carried
// scrap to set one up. Until dawn, every living crewmate within its radius
// can install and combine infusions as at the ship. Ship upgrades, full
// heal and banking stay at the ship. One per player per night.
constexpr int FIELD_STATION_SCRAP = 8;
constexpr float FIELD_STATION_RADIUS = 500.0f;
constexpr int FIELD_STATION_MAX = 8;
constexpr float CAMP_HEAL_PER_ALLY = 0.20f;  // more per crewmate in camp
// A downed player is carried into a crewmate's camp (revived there at the
// camp's heal); with nobody near they wake at the ship.
constexpr int DAWN_AMBUSH_SIZE[ROUND_COUNT] = {0, 4, 5};  // per wild camp
constexpr float DAWN_AMBUSH_DISTANCE = 420.0f;  // from the camp's centre

// Scrap is the crew's currency: counted, carried, banked at the ship.
// Every kill can drop a little (by tier: swarmer, caster, brute; an elite
// always drops its own amount), and a scrapyard pays out one big bundle.
// Carry a full bundle's weight or more and you are slowed until you bank
// or spend it: the haul home is the cost of a big load.
constexpr int SCRAP_BUNDLE = 10;      // a salvaged scrapyard
constexpr int SCRAP_HEAVY_LOAD = 10;  // carrying this much slows you
constexpr int SCRAP_CARRY_MAX = 200;  // fits the network byte
constexpr float SCRAP_DROP_CHANCE[3] = {0.35f, 0.5f, 1.0f};
constexpr int SCRAP_DROP_AMOUNT[3] = {1, 2, 3};
constexpr int SCRAP_DROP_ELITE = 4;

// Derelict turret repair: paid in carried scrap and quick (a moment's
// work, not a channel to sit through); the bill is the decision. Paid when
// the repair finishes, so walking away costs nothing.
constexpr int TURRET_REPAIR_SCRAP = 8;
constexpr float TURRET_REPAIR_SECONDS = 1.0f;
// Derelict turret repair: the noise draws one pack per turret (+1 body per
// extra crewmate), from this far out on the side away from the ship.
constexpr int REPAIR_NOISE_PACK = 4;
// A crashed probe, dug out and booted, maps the land this far around it.
constexpr float PROBE_REVEAL_RADIUS = 3000.0f;
constexpr float REPAIR_NOISE_DISTANCE = 650.0f;

// Enemy pressure. During a round the enemies live in camps at the map's
// points of interest (placed in arena.tmx); the only roaming spawns are
// prowlers, which fill long quiet gaps (below). The other pressure is raids
// on the ship. The living-enemy
// target below is for the boss fight only:
//   (BASE + PER_ROUND * round) * (0.55 + 0.45 * players) * ramp
constexpr float ENEMIES_BASE = 4.0f;
constexpr float ENEMIES_PER_ROUND = 4.0f;
constexpr float ENEMIES_RAMP = 0.6f;
constexpr float SPAWN_INTERVAL_MS = 3200.0f;  // boss fight top-up interval
// Objectives this far from the ship pay a second infusion.
constexpr float FAR_OBJECTIVE_DISTANCE = 1900.0f;
constexpr float RAID_FIRST_MS = 45000.0f;
constexpr float RAID_INTERVAL_MS = 45000.0f;
constexpr float SHIP_DAMAGE_SCALE = 0.5f;  // hull armor vs. enemy hits

// Prowlers (H4, issue #126): a round's only roaming spawn, and only to fill
// a gap. When no enemy has been within PROWLER_QUIET_RANGE of any living
// crewmate for PROWLER_QUIET_SECONDS, a small pack lands within reach of
// one of them (inside its aggro range, never on top of anyone or the
// ship). Only crewmates out of the ship's ring count. Camps stay the main
// event; this cuts the long empty walks.
constexpr float PROWLER_QUIET_SECONDS = 8.0f;
constexpr float PROWLER_QUIET_RANGE = 600.0f;  // ArenaSim's dead-time range
constexpr float PROWLER_SPAWN_MIN = 480.0f;    // from the chosen crewmate
constexpr float PROWLER_SPAWN_MAX = 580.0f;    // under the 620 px aggro range
constexpr int PROWLER_SIZE_MIN[3] = {2, 2, 3};
constexpr int PROWLER_SIZE_MAX[3] = {3, 4, 4};
// A prowler pack may bring the Behemoth (and only the Behemoth: prowlers
// fill gaps, they are not a second raid). It lands out in the field and
// marches on the ship from there, past the crewmate the pack found.
constexpr float PROWLER_BEHEMOTH_CHANCE[3] = {0.0f, 0.3f, 0.3f};

// Enemy questions in raids and stray packs (F6, issue #119). Every ship
// raid brings one, and a second with this chance by round; a stray pack
// (repair noise, dawn ambush, the boss fight's top-ups) brings one with
// this chance. Never more than QUESTION_MAX_LIVE alive at once, and never
// the same question twice in a row.
constexpr float QUESTION_SECOND_CHANCE[3] = {0.0f, 0.35f, 0.7f};
constexpr float QUESTION_STRAY_CHANCE[3] = {0.2f, 0.3f, 0.4f};
constexpr int QUESTION_MAX_LIVE = 3;
// Pressure (H4, #126): the question enemies hit this much harder than
// their base numbers. Only questions, so the danger stays on the enemies
// that telegraph it; camp trash and prowlers are unchanged.
constexpr float QUESTION_DAMAGE_MULT = 1.5f;  // needs review
// The Channeler stands this far behind its pack (away from the ship).
constexpr float QUESTION_CHANNELER_BEHIND = 110.0f;

// Ship tiers. The crew upgrades the ship between rounds with banked scrap:
//   0  the crash: nose down in the rubble (Ship.png)
//   1  dug out, set level and loosely patched (ShipPatched.png)
//   2  more fort than ship: sandbags, stairs, solar, a dish (ShipFort.png),
//      a hint that there may be no way off this planet
// Each tier raises the hull's max health and repairs it fully, widens the
// safe zone and its healing, and makes the roof turrets hit harder and
// reach further. Each tier's collision footprint is in arena.tmx (Tiled
// type "hull", "hull1", "hull2").
constexpr int SHIP_TIER_COUNT = 3;
// Scrap spent (at intermission) to reach each tier from the one before.
constexpr int SHIP_TIER_COST[SHIP_TIER_COUNT] = {0, 30, 50};
constexpr float SHIP_TIER_MAX_HEALTH[SHIP_TIER_COUNT] = {1500.0f, 2000.0f,
                                                         2600.0f};
// "Inside for the night", and where standing heals you.
// Ground lengths (Ground.h), like every ring round the ship: half of it up
// and down the screen, so they are 1.5x what they were when drawn round.
constexpr float SHIP_TIER_SAFE_RADIUS[SHIP_TIER_COUNT] = {630.0f, 720.0f,
                                                          840.0f};
// Standing by the ship patches you up (fraction of max health a second),
// at the cost of time on the clock.
// In the lobby the crew waits at the wreck: nobody walks out of the
// (tier 0) safe ring before the drop, so camps can't be reached early.
constexpr float LOBBY_LEASH_RADIUS = SHIP_TIER_SAFE_RADIUS[0];
constexpr float SHIP_TIER_HEAL_PER_SECOND[SHIP_TIER_COUNT] = {0.04f, 0.05f,
                                                              0.06f};
// The match opens just after the crash: the hull is badly damaged and
// burning, and scrap hauled home is what patches it up.
constexpr float SHIP_START_HEALTH = SHIP_TIER_MAX_HEALTH[0] * 0.35f;
// The crashed RV is about 11 m long (some 510 px on screen, 256 to either
// side of its centre): these reach just past its hull.
constexpr float SHIP_RADIUS = 240.0f;  // enemies attack inside this
// Walk anything you are hauling (scrap, a probe) inside this to deliver it.
// 225 px down the screen: past the hull (about 187) with room to stand.
constexpr float SHIP_DROP_RADIUS = 450.0f;
constexpr float SHIP_REPAIR_PER_SCRAP = 18.0f;

// Roof turrets. Each Derelict Turret objective the crew repairs stands one
// up on the ship's roof. It swivels on its round base to the nearest enemy
// in range and fires hard; a kill goes to whoever last hit the enemy, so it
// backs up the crew's fights instead of stealing them. Mounts are offsets
// from the ship's centre to the turret's foot on the roof as drawn
// (assets/sprites/actors/ShipTurret*.png on each tier's sheet).
constexpr int ROOF_TURRET_COUNT = 2;
constexpr float ROOF_TURRET_MOUNT_X[SHIP_TIER_COUNT][ROOF_TURRET_COUNT] = {
    {-140.0f, -10.0f}, {-100.0f, 20.0f}, {-130.0f, 20.0f}};
constexpr float ROOF_TURRET_MOUNT_Y[SHIP_TIER_COUNT][ROOF_TURRET_COUNT] = {
    {-168.0f, -214.0f}, {-195.0f, -250.0f}, {-230.0f, -295.0f}};
// Every enemy's health is multiplied by this at spawn (ENEMY_DEFS, the pack
// Brute and Hexer). It sets how long fights last: 4.0 puts the Mythic+ test
// pack at about 60 s against a crew of four: a real M+ opening pull is
// 45 s for a trained group burning it under Bloodlust (playtest 2026-12-06).
constexpr float ENEMY_HEALTH_SCALE = 4.0f;

// From the mount. Tier 0 kills a grunt in two shots, a pack Brute in six,
// whatever ENEMY_HEALTH_SCALE is. Was one shot on the 70-health grunt;
// scaled x3.33 (before the health scale), not x7, so the turrets do not
// melt the Behemoth, the Defender's question.
constexpr float ROOF_TURRET_RANGE[SHIP_TIER_COUNT] = {560.0f, 620.0f, 680.0f};
constexpr float ROOF_TURRET_DAMAGE[SHIP_TIER_COUNT] = {
    250.0f * ENEMY_HEALTH_SCALE, 315.0f * ENEMY_HEALTH_SCALE,
    385.0f * ENEMY_HEALTH_SCALE};
constexpr float ROOF_TURRET_INTERVAL_MS = 1100.0f;
constexpr float ROOF_TURRET_TURN_DEG_PER_S = 300.0f;
constexpr float ROOF_TURRET_AIM_TOLERANCE_DEG = 12.0f;  // fires once this close
// The muzzle relative to the foot, as drawn, for a barrel at heading a
// (radians, clockwise from straight down): reach along the barrel on the
// ground (halved in y by the 30 degree camera) and height above the foot.
constexpr float ROOF_TURRET_BARREL_PX = 89.0f;
constexpr float ROOF_TURRET_MUZZLE_LIFT_PX = 46.0f;

// Permadeath (a human, 2026-12-09: a roguelike). At 0 health a hero is
// dead for the rest of the run; nobody stands a body up. The one way back
// is a Winger's battle rez, once per hero per run (Player::soulSpent).

constexpr float PLAYER_RADIUS = 16.0f;
// Heroes keep a little personal space (playtest: the crew bunched into one
// blob). Closer than CREW_SPACING_PX centre to centre, they are eased apart
// at up to CREW_SPACING_PUSH_PX_S. A CPU gives way to a human; humans and
// CPUs among themselves share the push.
constexpr float CREW_SPACING_PX = 64.0f;
constexpr float CREW_SPACING_PUSH_PX_S = 150.0f;
constexpr float PICKUP_RADIUS = 40.0f;

constexpr int SCORE_OBJECTIVE = 150;
constexpr int SCORE_SCRAP = 10;  // per scrap banked
constexpr int SCORE_REVIVE = 120;
constexpr int SCORE_DEATH = -100;
constexpr int SCORE_BOSS = 500;

// Hitstop: when a melee hit lands, the attacker's swing and the target both
// hold for a beat. Heavier hits hold longer; Haste cuts it, so a hasted
// fighter's hits run together (Wade: boom, pause, boom ... bap-bap-bap).
//   ms = min(MAX, BASE + PER_DAMAGE * power) / (1 + HASTE_CUT * haste)
// where power is the hit's damage after crit and Empowered, before armour.
constexpr float HITSTOP_BASE_MS = 60.0f;
constexpr float HITSTOP_MS_PER_DAMAGE = 2.0f;
constexpr float HITSTOP_MAX_MS = 250.0f;
constexpr float HITSTOP_HASTE_CUT = 0.3f;
// The boss barely flinches, so four players cannot pin it in place.
constexpr float HITSTOP_BOSS_TARGET_SCALE = 0.25f;

// Auto-attacks (League of Legends as the baseline).
// The server starts a swing on a target this much beyond the attack range,
// so a client that stopped at the edge of range (seeing enemies a little
// late) is never refused.
constexpr float ATTACK_RANGE_SLACK = 30.0f;
// Clients stop chasing this far inside the range, so a step by the target
// does not end the swing streak.
constexpr float ATTACK_RANGE_MARGIN = 8.0f;
// Modern (WASD) controls: after the release the hero stays planted this long
// (the follow-through). Classic controls can move at once: that is the
// animation cancel.
constexpr float ATTACK_FOLLOW_THROUGH_MS = 150.0f;
// Attack-move picks up the nearest enemy within the attack range plus this.
constexpr float ATTACK_MOVE_ACQUIRE = 110.0f;
// Kade: how far from him a mirror can be set (attack-move's preview ring).
constexpr float KADE_MIRROR_RANGE = 240.0f;
// Kade: how far his auto-attack shot reaches, from him and on from a mirror.
constexpr float KADE_SHOT_RANGE = 400.0f;
// El Presidente: how far Látigo's whip runs at most (attack-move's ring).
constexpr float PRESIDENTE_THROW_RANGE = 420.0f;

// --- Mythic+ pack spike (docs/design/MPLUS_SPIKE.md) ----------------------
// Role rules every hero of an archetype gets.
// Defender plate: enemy melee hits on a Defender are cut to this.
constexpr float DEFENDER_PLATE = 0.5f;
// Volgore (MPLUS_SPIKE.md). Pain p: missing health (0..1); in the red,
// 1 + how full the red bar is (up to 2).
constexpr float VOLGORE_REACH_MIN = 125.0f;  // at full health
constexpr float VOLGORE_REACH_MAX = 290.0f;  // near death and in the red
// Chain Drag: past where a camp notices him (300), so he pulls the pack and
// not the other way round. It grows by as much as his Reach does.
constexpr float VOLGORE_DRAG_MIN = 500.0f;  // at full health
constexpr float VOLGORE_DRAG_HALF_ANGLE = 25.0f;
constexpr float VOLGORE_AUTO_RANGE = 125.0f;     // the auto: fixed, not Reach
constexpr int VOLGORE_AUTO_FURY = 5;             // Fury per auto that lands
constexpr float VOLGORE_DAMAGE_PER_PAIN = 1.2f;  // +120% at p = 1
constexpr float VOLGORE_SPEED_PER_PAIN = 0.5f;   // +50% attack speed at p = 1
constexpr float VOLGORE_INTO_RED_MULT = 4.0f;    // R: the passive x4
constexpr float VOLGORE_INTO_RED_MS = 6000.0f;
constexpr float VOLGORE_INTO_RED_LIFESTEAL = 0.25f;
constexpr float VOLGORE_RED_MS = 6000.0f;  // time to fill the red bar
constexpr float VOLGORE_RED_DEPTH = 0.5f;  // of max health
constexpr int VOLGORE_FURY_MAX = 100;
// Gore lasts longer than its cooldown, so it can be kept on; pressing it
// again refreshes it and adds nothing, so pressing early wastes the rest.
constexpr float VOLGORE_GORE_MS = 8000.0f;
constexpr float VOLGORE_GORE_COOLDOWN_MS = 6000.0f;
static_assert(VOLGORE_GORE_COOLDOWN_MS < VOLGORE_GORE_MS);
constexpr int VOLGORE_GORE_STACKS = 2;  // of Wound
// Kit state replicated in kitMode: Fury in the low 7 bits, Into the Red
// active in the top bit.
constexpr uint8_t VOLGORE_INTO_RED_BIT = 0x80;
// Striker opening: a Striker's hits on a stunned, airborne or grappled enemy
// deal this much more. The Playmaker makes the opening; the Striker cashes it.
constexpr float STRIKER_OPENING = 1.5f;
// The Playmaker's Interrupt (Zephyr's Stolen Breath): what it leaves behind.
constexpr float INTERRUPT_SILENCE_MS = 3000.0f;
// Poise (docs/design/ZEPHYR_KIT.md). Every pack enemy has a bar; a
// Playmaker fills it, everyone else chips at it. Winded from POISE_WINDED:
// it swings slower and hits softer. Full: it breaks (interrupted, Stunned
// and Off Balance, then Silenced), and anyone may start filling it again.
constexpr float POISE_MAX = 100.0f;
constexpr float POISE_MAX_HEAVY = 300.0f;  // bosses and the Behemoth
constexpr float POISE_WINDED = 60.0f;      // of POISE_MAX (scaled for heavies)
constexpr float POISE_DRAIN_DELAY_MS = 3000.0f;
constexpr float POISE_DRAIN_PER_S = 15.0f;
constexpr float POISE_PER_HIT = 2.0f;  // any hero's hit, but Zephyr's own
constexpr float POISE_BREAK_STUN_MS = 2000.0f;
constexpr float POISE_BREAK_SILENCE_MS = 3000.0f;  // after the Stun
constexpr float OFF_BALANCE_TAKEN = 1.25f;
constexpr float OFF_BALANCE_TAKEN_HEAVY = 1.2f;
constexpr float OFF_BALANCE_HEAVY_MS = 5000.0f;
// Shatter (docs/design/ZEPHYR_KIT.md): a break on an enemy that is still
// Off Balance bursts. A modest hit on it and a smaller one on mobs around
// it, and every mob it hits is Shattered: an Opening for a Striker (the
// +STRIKER_OPENING) for SHATTER_OPENING_MS, stunned or not, bosses too.
// The Playmaker sets the pack up; the Striker cashes it.
constexpr float SHATTER_DAMAGE = 25.0f;         // the broken enemy
constexpr float SHATTER_SPLASH_DAMAGE = 10.0f;  // each mob around it
constexpr float SHATTER_RADIUS = 185.0f;
constexpr float SHATTER_OPENING_MS = 2000.0f;
constexpr float WINDED_DAMAGE = 0.85f;      // its hits
constexpr float WINDED_ATTACK_RATE = 0.8f;  // its windups and recovery
// Zephyr's twelve-slot kit (docs/design/ZEPHYR_KIT.md).
constexpr float ZEPHYR_MANA_MAX = 100.0f;
constexpr float ZEPHYR_MANA_REGEN_COMBAT = 3.0f;  // per second
constexpr float ZEPHYR_MANA_REGEN_IDLE = 8.0f;
constexpr float ZEPHYR_COMBAT_MS = 5000.0f;  // in combat this long after a hit
constexpr int ZEPHYR_STATIC_MAX = 4;
constexpr int ZEPHYR_TAILWIND_MAX = 5;
// The burn cycle: Storm Cell every 45 s (lasts 12 s), Hurricane every 90 s
// (lasts 15 s), Calm Before the Storm 3 s before each burn (a human,
// 2026-12-07: 3 s to its full effect, 45 s to line up with every cell).
constexpr float ZEPHYR_CELL_COOLDOWN_MS = 45000.0f;
constexpr float ZEPHYR_CELL_MS = 12000.0f;
constexpr float ZEPHYR_HURRICANE_MS = 15000.0f;
constexpr float ZEPHYR_CALM_COOLDOWN_MS = 45000.0f;
constexpr float ZEPHYR_CALM_MS = 3000.0f;
// Mana a second while the Hurricane rages (a human, 2026-12-07).
constexpr float ZEPHYR_HURRICANE_REGEN = 12.0f;
// The Playmaker's CPU stands within this of the caster it must kick
// (Stolen Breath reaches 560), and walks back in past KICK_LEASH.
constexpr float PLAYMAKER_KICK_SPOT = 380.0f;
constexpr float PLAYMAKER_KICK_LEASH = 480.0f;
// Kit state replicated in kitMode: Static in the low 3 bits, Tailwind in
// the next 3, Hurricane raging, Storm Front up.
constexpr uint8_t ZEPHYR_STATIC_MASK = 0x07;
constexpr int ZEPHYR_TAILWIND_SHIFT = 3;
constexpr uint8_t ZEPHYR_TAILWIND_MASK = 0x38;
constexpr uint8_t ZEPHYR_HURRICANE_BIT = 0x40;
constexpr uint8_t ZEPHYR_FRONT_BIT = 0x80;
// Isaac's twelve-slot kit (docs/design/ISAAC_KIT.md). Replicated: mana in
// resource, Light in propX, Devotion in propY, the lantern at kitX/kitY
// (carried by linkId, 0 on the ground), and these bits in kitMode.
constexpr float ISAAC_MANA_MAX = 100.0f;
constexpr float ISAAC_MANA_REGEN_COMBAT = 2.0f;  // per second
constexpr float ISAAC_MANA_REGEN_IDLE = 8.0f;
constexpr float ISAAC_COMBAT_MS = 5000.0f;
constexpr float ISAAC_DEVOTION_MAX = 5.0f;
constexpr float ISAAC_LIGHT_MAX = 225.0f;  // was 150 (a human, 2026-12-10)
// 330: 1.5x the first 220 (a human, 2026-12-09: "a bit too tiny").
// 380: +15% when it went flat on the ground (a human, 2026-12-24).
constexpr float ISAAC_LANTERN_RADIUS = 380.0f;
constexpr float ISAAC_LANTERN_REACH = 520.0f;  // how far he throws it
// Kindle burns each enemy in the light for this share of its Light.
constexpr float ISAAC_KINDLE_SMITE_SHARE = 0.2f;
constexpr float ISAAC_HEAL_RANGE = 480.0f;
constexpr uint8_t ISAAC_STORED_SANCTUARY_BIT = 0x01;
constexpr uint8_t ISAAC_STORED_LAST_LIGHT_BIT = 0x02;
constexpr uint8_t ISAAC_DAWN_BIT = 0x04;
constexpr uint8_t ISAAC_PRAYER_BIT = 0x08;
constexpr uint8_t ISAAC_STORED_CLEANSE_BIT = 0x10;  // Mending in the lantern
// Hallowing is instant with two charges, one back every 5 s (a human,
// 2026-12-09): the charges ready, in kitMode bits 5-6.
constexpr int ISAAC_HALLOW_CHARGES = 2;
constexpr float ISAAC_HALLOW_RECHARGE_MS = 5000.0f;
constexpr int ISAAC_HALLOW_SHIFT = 5;
constexpr uint8_t ISAAC_HALLOW_MASK = 0x60;
// Mina's twelve-slot kit (docs/design/MINA_KIT.md): a C4 ball that bounces
// head to head and comes back, gaining Heat, and goes off when she says so.
// Replicated: the ball at kitX/kitY, the Big One at propX/propY, the ball's
// Heat in the low four bits of resource and the Big One's in the high four,
// her bounty mark in linkId, and in kitMode the ball's state (low three bits)
// plus the flags below.
constexpr int MINA_HEAT_MAX = 10;
// Detonate's blast: this wide, plus this much per point of Heat.
// Penalty: (30 + 12 per Heat) on one enemy, x2.5 below 40% health (the
// kit and her pilot's overkill check both read these).
constexpr float MINA_PENALTY_DAMAGE = 30.0f;
constexpr float MINA_PENALTY_PER_HEAT = 12.0f;
constexpr float MINA_EXECUTE_BELOW = 0.4f;
constexpr float MINA_EXECUTE_MULT = 2.5f;
constexpr float MINA_BLAST_RADIUS = 80.0f;
constexpr float MINA_BLAST_RADIUS_PER_HEAT = 10.5f;
constexpr float MINA_BIG_RADIUS = 160.0f;  // the Big One
constexpr float MINA_BIG_RADIUS_PER_HEAT = 11.5f;
constexpr uint8_t MINA_BALL_MASK = 0x07;
constexpr uint8_t MINA_BALL_FEET = 0;       // at her feet: hers to kick
constexpr uint8_t MINA_BALL_FLYING = 1;     // out, bouncing head to head
constexpr uint8_t MINA_BALL_RETURNING = 2;  // on its way back to her
constexpr uint8_t MINA_BALL_STUCK = 3;      // Stick: riding an enemy
constexpr uint8_t MINA_BALL_GROUND = 4;     // lying armed (Bicycle Kick)
constexpr uint8_t MINA_BALL_GONE = 5;       // blown; a new one is forming
constexpr uint8_t MINA_PERFECT_BIT = 0x08;  // a Kick now is Perfect
constexpr uint8_t MINA_BIG_BIT = 0x10;      // the Big One is down
constexpr uint8_t MINA_ZONE_BIT = 0x20;     // In the Zone
constexpr uint8_t MINA_DIVE_BIT = 0x40;
// The Big One is a second ball (propX/propY, its Heat in resource's high
// nibble): a Kick now would be Perfect off it. At her feet, propX/propY are
// her own position.
constexpr uint8_t MINA_BIG_PERFECT_BIT = 0x80;
// kitDetail: how far each ball is along its lob back to her (her own in the
// low byte, the Big One in the high): 0 not in a lob, else 1 to 127 for take
// off to landing. The top bit: out of a lob, it is stopped on a head; in one,
// it is Call for It's longer lob.
constexpr int MINA_ARC_STEPS = 126;
constexpr uint8_t MINA_STOPPED_BIT = 0x80;
constexpr uint8_t MINA_RECALL_BIT = 0x80;
constexpr uint8_t minaTrip(bool inArc, float arc, bool stopped, bool recall) {
  const float t = arc < 0.0f ? 0.0f : (arc > 1.0f ? 1.0f : arc);
  return static_cast<uint8_t>(
      (inArc ? 1 + static_cast<int>(t * MINA_ARC_STEPS + 0.5f) : 0) |
      ((inArc ? recall : stopped) ? MINA_STOPPED_BIT : 0));
}
constexpr bool minaStopped(uint8_t trip) { return trip == MINA_STOPPED_BIT; }
constexpr bool minaRecalled(uint8_t trip) { return trip > MINA_RECALL_BIT; }
constexpr uint8_t minaTripOf(uint16_t kitDetail, bool big) {
  return static_cast<uint8_t>(big ? kitDetail >> 8 : kitDetail & 0xFF);
}
// 0 to 1 along the lob, or below 0 when it is not in one.
constexpr float minaArc(uint8_t trip) {
  const int step = trip & 0x7F;
  return step == 0 ? -1.0f : static_cast<float>(step - 1) / MINA_ARC_STEPS;
}
inline int minaHeat(uint8_t resource) { return resource & 0x0F; }
inline int minaBigHeat(uint8_t resource) { return resource >> 4; }
// Judas, the Fallen Ronin (docs/design/JUDAS_DOSSIER.md; numbers in
// include/config/JudasConfig.h). Replicated: Mastery stacks in resource, how
// far through the phase he is in kitMeter (0-200), the golden window as
// shares of the cast in kitX and kitY, the ms until a Mastery stack drops in
// propX, Passing Cut charges in propY, and in kitMode the phase (low three
// bits) with the slot being prepared or sheathed above it.
enum class JudasPhase : uint8_t {
  Idle,
  Preparing,
  Sheathing,
  Silence,
  Unmoved
};
constexpr uint8_t judasMode(JudasPhase phase, int slot) {
  return static_cast<uint8_t>(static_cast<uint8_t>(phase) | (slot << 3));
}
constexpr JudasPhase judasPhase(uint8_t kitMode) {
  return static_cast<JudasPhase>(kitMode & 0x07);
}
constexpr int judasSlot(uint8_t kitMode) { return kitMode >> 3; }

// Valthor, the Sovereign (docs/design/valthor-kit.md; numbers in
// include/config/ValthorConfig.h). Replicated: his sigils and the bits below
// in kitMode, what Aegis has stored in kitMeter, the middle of his domain in
// kitX and kitY, the last spell he cast in propX (valthorLastSpell; 0: no
// domain yet), the ms Regent has left in propY with the ally who has the
// domain in linkId, how far his ritual has grown in resource (255: full),
// and in kitDetail what is left of The Spare and the spells he is holding.
enum class ValthorSource : uint8_t { None, Iron, Blood, Abyss };
constexpr int VALTHOR_SIGILS = 3;
constexpr uint8_t VALTHOR_AEGIS_BIT = 0x40;        // the next hit is swallowed
constexpr uint8_t VALTHOR_RETURNING_BIT = 0x80;    // his armor lies empty
constexpr uint16_t VALTHOR_SPARE_USED_BIT = 0x01;  // his own second life
constexpr uint16_t VALTHOR_PROMISE_USED_BIT = 0x02;  // an ally's
constexpr uint16_t VALTHOR_PROMISED_BIT = 0x04;      // promised, not yet used
// Two bits a sigil, oldest first.
constexpr uint8_t valthorPackSigils(ValthorSource a, ValthorSource b,
                                    ValthorSource c) {
  return static_cast<uint8_t>(static_cast<int>(a) | static_cast<int>(b) << 2 |
                              static_cast<int>(c) << 4);
}
constexpr ValthorSource valthorSigil(uint8_t kitMode, int i) {
  return static_cast<ValthorSource>((kitMode >> (2 * i)) & 0x03);
}

// The ten spells Invoke makes of three sigils (their order does not matter).
// To swap one: its row in valthorSpell, its case in ValthorKit::perform, its
// numbers in ValthorConfig.h and its kit.valthor.spellN text.
enum class ValthorSpell : uint8_t {
  None,
  AllBlowsAreMine,  // QQQ
  Conscript,        // QQW
  Summons,          // QQE
  Exsanguinate,     // WWW, a ritual
  Tribute,          // WWQ
  Bloodline,        // WWE
  HandBelow,        // EEE, a ritual
  Kneel,            // EEQ
  Usurp,            // EEW
  DarkBargain,      // QWE, a ritual
};
constexpr int VALTHOR_SPELLS = 10;
constexpr ValthorSpell valthorSpell(ValthorSource a, ValthorSource b,
                                    ValthorSource c) {
  using S = ValthorSource;
  using Spell = ValthorSpell;
  if (a == S::None || b == S::None || c == S::None) return Spell::None;
  const int iron = (a == S::Iron) + (b == S::Iron) + (c == S::Iron);
  const int blood = (a == S::Blood) + (b == S::Blood) + (c == S::Blood);
  const int abyss = 3 - iron - blood;
  if (iron == 3) return Spell::AllBlowsAreMine;
  if (iron == 2) return blood == 1 ? Spell::Conscript : Spell::Summons;
  if (blood == 3) return Spell::Exsanguinate;
  if (blood == 2) return iron == 1 ? Spell::Tribute : Spell::Bloodline;
  if (abyss == 3) return Spell::HandBelow;
  if (abyss == 2) return iron == 1 ? Spell::Kneel : Spell::Usurp;
  return Spell::DarkBargain;
}
constexpr ValthorSpell valthorSpell(uint8_t kitMode) {
  return valthorSpell(valthorSigil(kitMode, 0), valthorSigil(kitMode, 1),
                      valthorSigil(kitMode, 2));
}
constexpr bool valthorIsRitual(ValthorSpell spell) {
  return spell == ValthorSpell::Exsanguinate ||
         spell == ValthorSpell::HandBelow || spell == ValthorSpell::DarkBargain;
}
// The source a spell is mostly made of; None for one of each.
constexpr ValthorSource valthorMostly(ValthorSpell spell) {
  switch (spell) {
    case ValthorSpell::AllBlowsAreMine:
    case ValthorSpell::Conscript:
    case ValthorSpell::Summons:
      return ValthorSource::Iron;
    case ValthorSpell::Exsanguinate:
    case ValthorSpell::Tribute:
    case ValthorSpell::Bloodline:
      return ValthorSource::Blood;
    case ValthorSpell::HandBelow:
    case ValthorSpell::Kneel:
    case ValthorSpell::Usurp:
      return ValthorSource::Abyss;
    default:
      return ValthorSource::None;
  }
}
// kitDetail, above The Spare's three bits: the ritual he is performing (2
// bits), The Whisper (2), and the spells in Scheme and Contingency (4 each).
constexpr uint16_t valthorPackDetail(ValthorSpell ritual, ValthorSource whisper,
                                     ValthorSpell scheme,
                                     ValthorSpell contingency) {
  const int kind = ritual == ValthorSpell::Exsanguinate  ? 1
                   : ritual == ValthorSpell::HandBelow   ? 2
                   : ritual == ValthorSpell::DarkBargain ? 3
                                                         : 0;
  return static_cast<uint16_t>(kind << 3 | static_cast<int>(whisper) << 5 |
                               static_cast<int>(scheme) << 7 |
                               static_cast<int>(contingency) << 11);
}
constexpr ValthorSpell valthorRitual(uint16_t kitDetail) {
  constexpr ValthorSpell KINDS[4] = {
      ValthorSpell::None, ValthorSpell::Exsanguinate, ValthorSpell::HandBelow,
      ValthorSpell::DarkBargain};
  return KINDS[(kitDetail >> 3) & 0x03];
}
constexpr ValthorSource valthorWhisper(uint16_t kitDetail) {
  return static_cast<ValthorSource>((kitDetail >> 5) & 0x03);
}
constexpr ValthorSpell valthorScheme(uint16_t kitDetail) {
  return static_cast<ValthorSpell>((kitDetail >> 7) & 0x0F);
}
constexpr ValthorSpell valthorContingency(uint16_t kitDetail) {
  return static_cast<ValthorSpell>((kitDetail >> 11) & 0x0F);
}
// propX: 0 before he has a domain, else 1 + the last spell he cast.
constexpr ValthorSpell valthorLastSpell(float propX) {
  return propX < 1.0f ? ValthorSpell::None
                      : static_cast<ValthorSpell>(static_cast<int>(propX) - 1);
}

// Wade, the Boxer (docs/design/wade-kit.md; numbers in
// include/config/WadeConfig.h). Replicated: gas in resource (0-100),
// momentum + 100 in kitMeter (0 back foot ... 200 on top), fatigue (0-1) in
// kitX, the round in kitY, the corner's calls in propX (wadeCalls), and in
// propY what the mode is counting (the stool's ticks left, the ref's count,
// or the punches of the call landed so far). These bits in kitMode:
constexpr uint8_t WADE_SITTING_BIT = 0x01;  // on the stool
constexpr uint8_t WADE_DOWN_BIT = 0x02;     // knocked down, the ref counting
constexpr uint8_t WADE_FINAL_BIT = 0x04;    // The Final Round
constexpr uint8_t WADE_COUNTER_BIT = 0x08;  // slipped one: next punch counters
constexpr uint8_t WADE_GUARD_BIT = 0x10;
constexpr uint8_t WADE_CLINCH_BIT = 0x20;
constexpr uint8_t WADE_SPENT_BIT = 0x40;  // after The Final Round
constexpr uint8_t WADE_BELL_BIT = 0x80;   // the speed burst after the bell
// The corner's calls (Noah's corner combos, Dec 23): each pays its own
// reward on its last punch (docs/design/wade-kit.md). 1 jab, 2 cross,
// 3 hook, B to the body, H to the head.
enum class WadeCall : uint8_t {
  None = 0,
  OneOneTwo,     // 1-1-2: a head buff stack (Jab and Cross procs)
  OneTwoThree,   // 1-2-3: the hook hits harder and wider
  TwoThreeTwo,   // 2-3-2: an execute on the last cross
  HeadBodyHead,  // 1H-1B-1H: a head and a body buff stack
  BodyBody,      // 1B-2B: two extra Worn Down
  OneBodyBody,   // 1-1B-2B: a body buff stack (Body Jab and Body Cross procs)
  TwoBodyTwo,    // 2-1B-2: Slip's and Guard's cooldowns shorter
  Count
};
static_assert(static_cast<int>(WadeCall::Count) <= 8,
              "wadePackCalls packs a call in 3 bits");
// The punches a combination is made of (3 bits each, wadePackCombo).
enum class WadePunch : uint8_t {
  None = 0,
  Jab,
  Cross,
  Hook,
  BodyJab,
  BodyCross,
};
// The punches of each call, in order. The kit checks them and the client
// draws them, from this one table.
constexpr int WADE_COMBO_MAX = 3;
struct WadeCallDef {
  WadePunch seq[WADE_COMBO_MAX];
  int length;
};
constexpr WadeCallDef wadeCallDef(WadeCall call) {
  using P = WadePunch;
  switch (call) {
    case WadeCall::OneOneTwo:
      return {{P::Jab, P::Jab, P::Cross}, 3};
    case WadeCall::OneTwoThree:
      return {{P::Jab, P::Cross, P::Hook}, 3};
    case WadeCall::TwoThreeTwo:
      return {{P::Cross, P::Hook, P::Cross}, 3};
    case WadeCall::HeadBodyHead:
      return {{P::Jab, P::BodyJab, P::Jab}, 3};
    case WadeCall::BodyBody:
      return {{P::BodyJab, P::BodyCross, P::None}, 2};
    case WadeCall::OneBodyBody:
      return {{P::Jab, P::BodyJab, P::BodyCross}, 3};
    case WadeCall::TwoBodyTwo:
      return {{P::Cross, P::BodyJab, P::Cross}, 3};
    default:
      return {{P::None, P::None, P::None}, 0};
  }
}
// The combination in progress, in PlayerState::kitDetail: the last three
// punches landed (3 bits each, oldest first), and whether the call was just
// completed.
constexpr uint16_t WADE_COMBO_DONE_BIT = 1 << 9;
inline WadePunch wadeComboPunch(uint16_t detail, int i) {
  return static_cast<WadePunch>((detail >> (3 * i)) & 0x07);
}
// Worn Down on an enemy, in NetworkEnemyState::worn: the stacks (3 bits, up
// to 5) and the time left in quarter seconds (5 bits). 0 for none.
constexpr float WADE_WORN_STEP_MS = 250.0f;
inline uint8_t wadePackWorn(int stacks, float leftMs) {
  assert(stacks >= 0 && stacks <= 0x07);
  if (stacks == 0 || leftMs <= 0.0f) return 0;
  const int steps = static_cast<int>(leftMs / WADE_WORN_STEP_MS);
  return static_cast<uint8_t>(stacks | (steps > 31 ? 31 : steps) << 3);
}
inline int wadeWornStacks(uint8_t worn) { return worn & 0x07; }
inline float wadeWornLeftMs(uint8_t worn) {
  return (worn >> 3) * WADE_WORN_STEP_MS;
}
// propX packs the three calls offered (3 bits each) and which was taken
// (1-3 in the next 2 bits, 0 for none yet).
inline float wadePackCalls(WadeCall a, WadeCall b, WadeCall c, int taken) {
  return static_cast<float>(static_cast<int>(a) | static_cast<int>(b) << 3 |
                            static_cast<int>(c) << 6 | taken << 9);
}
inline WadeCall wadeOffered(float propX, int i) {
  return static_cast<WadeCall>((static_cast<int>(propX) >> (3 * i)) & 0x07);
}
inline int wadeTaken(float propX) {
  return (static_cast<int>(propX) >> 9) & 0x03;
}
inline WadeCall wadeCall(float propX) {
  const int t = wadeTaken(propX);
  return t == 0 ? WadeCall::None : wadeOffered(propX, t - 1);
}
// The procs waiting (4 bits, the WADE_PROC_* below), the head buff stacks
// and the body buff stacks (3 bits each, up to 5) ride in propX above the
// calls, so the HUD can light the finishers and count the stacks: bits
// 11-14, 15-17 and 18-20. A float holds them exactly.
constexpr int WADE_HUD_PROC_SHIFT = 11;
constexpr int WADE_HUD_HEAD_SHIFT = 15;
constexpr int WADE_HUD_BODY_SHIFT = 18;
inline float wadePackHud(float propX, int procs, int headStacks,
                         int bodyStacks) {
  const int low = static_cast<int>(propX);
  assert(low >= 0 && low <= 0x7FF);  // only the calls so far
  assert(procs >= 0 && procs <= 0x0F);
  assert(headStacks >= 0 && headStacks <= 0x07);
  assert(bodyStacks >= 0 && bodyStacks <= 0x07);
  return static_cast<float>(low | procs << WADE_HUD_PROC_SHIFT |
                            headStacks << WADE_HUD_HEAD_SHIFT |
                            bodyStacks << WADE_HUD_BODY_SHIFT);
}
inline int wadeHudProcs(float propX) {
  return (static_cast<int>(propX) >> WADE_HUD_PROC_SHIFT) & 0x0F;
}
inline int wadeHudHeadStacks(float propX) {
  return (static_cast<int>(propX) >> WADE_HUD_HEAD_SHIFT) & 0x07;
}
inline int wadeHudBodyStacks(float propX) {
  return (static_cast<int>(propX) >> WADE_HUD_BODY_SHIFT) & 0x07;
}
// Server side (the CPU pilot and the sim read them; the HUD gets them packed
// in propX, wadePackHud): Player::kitCounter[1] and [2] hold the head and body
// buff stacks, and kitCounter[3] the procs waiting, as these bits.
constexpr int WADE_PROC_POWER_HARD = 0x01;  // Jab: next Power Shot harder
constexpr int WADE_PROC_POWER_FREE = 0x02;  // Cross: next Power Shot free
constexpr int WADE_PROC_LIVER_HARD = 0x04;  // Body Jab: stacks count harder
constexpr int WADE_PROC_LIVER_HALF = 0x08;  // Body Cross: half stays behind
inline float wadeMomentum(uint8_t kitMeter) {
  return static_cast<float>(kitMeter) - 100.0f;
}

// The pack. Brutes: the Venoxarid enforcer, built to be tanked.
constexpr int PACK_BRUTES = 3;
constexpr float BRUTE_HEALTH = 1400.0f;
constexpr float BRUTE_DAMAGE = 22.0f;
// Every Nth swing is a Crushing Blow: a long red wind-up, then a hit this
// many times harder. The Defender's cue to use a cooldown.
constexpr int BRUTE_HEAVY_EVERY = 4;
constexpr float BRUTE_HEAVY_WINDUP_MS = 1400.0f;
constexpr float BRUTE_HEAVY_MULT = 2.5f;
// Its bleed stops adding stacks at this many on the target (KIT_PROPOSALS
// rule 3), so the tank's Wound has a ceiling the healer can see.
constexpr int BRUTE_WOUND_CAP = 3;
// Enemy Wound (issue #126): Wound from enemies was two thirds of the crew's
// health lost, and none of it a readable hit. ArenaSim flags --wound-refresh,
// --wound-cap and --wound-scale compare these without code edits.
// - Refresh: does a new enemy stack reset the timer on the stacks already
//   there? Off: enemy Wound runs out 6 s after it started; more hits make it
//   hurt more, never last longer.
constexpr bool ENEMY_WOUND_REFRESHES = true;
// - Cap: a Grunt's or a Behemoth's Wound stops adding stacks at this many on
//   the target, like a pack Brute's. 0 = no cap (the 10-stack maximum).
constexpr int GRUNT_WOUND_CAP = 0;
constexpr int BEHEMOTH_WOUND_CAP = 0;
// The same cap for every other enemy (Juggernaut, Warden, Channeler, ...).
constexpr int OTHER_ENEMY_WOUND_CAP = 0;
// - Scale: enemy Wound stacks scale with the enemy damage multipliers (the
//   global one and QUESTION_DAMAGE_MULT), fractions carried per enemy.
constexpr bool ENEMY_WOUND_SCALES = false;
// Training dummies (--training): they never die. Back to full health once
// nobody has hit them for this long, or if they drop below the floor.
// Low enough that one hit visibly moves its bar (Noah, 2026-12-29: at
// 100000 a Liver cone's 137 moved nothing and read as no hit at all).
constexpr float DUMMY_HEALTH = 3000.0f;
constexpr float DUMMY_RESET_MS = 5000.0f;
constexpr float DUMMY_FLOOR = 0.1f;
// How far the clump of dummies sits from the lone one, and how many.
constexpr int DUMMY_CLUMP = 5;
// Hexers: casters on the Channeler's body. A weak bolt, and Venom Volley, a
// hard cast (shielded bar) that only an Interrupt stops.
constexpr int PACK_HEXERS = 2;
constexpr float HEXER_HEALTH = 650.0f;
constexpr float HEXER_BOLT_DAMAGE = 14.0f;
constexpr float HEXER_ENGAGE_RANGE = 700.0f;
constexpr float HEXER_FIRST_CAST_MS = 2500.0f;  // the second Hexer adds the gap
constexpr float HEXER_CAST_GAP_MS = 4500.0f;    // between the two Hexers
constexpr float HEXER_CAST_MS = 2500.0f;
constexpr float HEXER_COOLDOWN_MS = 11000.0f;  // after a volley goes off
constexpr float HEXER_RETRY_MS = 9000.0f;      // after it is interrupted
constexpr float HEXER_VOLLEY_RANGE = 650.0f;
constexpr float HEXER_VOLLEY_DAMAGE = 22.0f;
constexpr int HEXER_VOLLEY_POISON = 3;
// Miasma, the pack's rot: every pulse each hero gains a Poison stack for
// each living pack member near them, while below the cap.
constexpr float MIASMA_PULSE_MS = 3000.0f;
constexpr float MIASMA_RADIUS = 200.0f;
constexpr int MIASMA_CAP = 2;
}  // namespace Tuning

// What an enemy is in a Mythic+ pack (0 = not in one).
enum class PackRole : uint8_t { None = 0, Brute = 1, Hexer = 2 };

// ---------------------------------------------------------------------------
// Instances (docs/design/INSTANCE_0.md, INSTANCE_0_PLAN.md). The mobs of
// Instance 0: the yard (segment 1), the brood pens (2) and the altar (3).
// Each stands on a checked-in body (an EnemyKind) and carries its own kit;
// the map names it (spawn property "mob", tools/maps/instance0_layout.py's
// keys).
// ---------------------------------------------------------------------------
enum class InstanceMob : uint8_t {
  None = 0,
  Thug = 1,            // fodder: Leech Bite, Acid Splash
  Enforcer = 2,        // mid: Frenzy (crowd control resets it)
  Hexer = 3,           // mid caster: Venom Volley (kick), Spit
  Hulk = 4,            // anchor, CC-immune: Crushing Blow, Sweeping Breath,
                       // Binding Spit
  Ringleader = 5,      // anchor, CC-immune: Blood Toll, Gut Hook
  Pylon = 6,           // gate: Unstable Pulse; holds a door shut
  IronJuggernaut = 7,  // Boss 1 (INSTANCE_0_PLAN.md): Salvage and Refit,
                       // Overload Cells, Breached, Piston Stomp, Rivet
                       // Spray, Oil Slick, Hammer Arm
  // Segments 2 and 3 (INSTANCE_0_PACKS.md). For now plain stand-ins on
  // their planned bodies: they walk, swing or cast bolts, nothing more.
  BroodHexer = 8,      // mid caster: Venom Bolt, Evolve
  ChainWarden = 9,     // anchor, CC-immune: Corrosive Bite, Rattle Chains
  Bleeder = 10,        // mid: Bloodletting
  Hatchling = 11,      // add from the eggs: Hatch, Nascent Hunger
  CoilSpawn = 12,      // Boss 2's add: Mirror, Toxic Atrophy
  Cutter = 13,         // mid: Laced Edge
  Chosen = 14,         // anchor caster: Mass Envenom, Toxic Surge
  Venomling = 15,      // fodder: Venom Burst
  Colossus = 16,       // the mini-boss (holds the gate room's exit)
  Conduit = 17,        // gate: binds the Colossus
  BroodOverlord = 18,  // Boss 2 (no script yet: fights in melee)
  AltarFiend = 19,     // Boss 3 (EnemyBoss.cpp)
  Sapper = 20,         // demolitionist: rushes a hero (Grunt rules; the
                       // suicide detonation is not built yet)
};
constexpr int INSTANCE_MOB_COUNT = 21;

struct InstanceMobDef {
  const char* key;   // the layout's key ("thug")
  const char* name;  // what a player reads
  EnemyKind body;    // the checked-in body it is drawn with
  bool elite;        // drawn as the body's elite
  float health;      // final health (no ENEMY_HEALTH_SCALE on top)
  float damage;      // per swing / bolt
  float drawScale;   // on top of the body's own scale
  bool ccImmune;     // stuns, roots, knock-ups do nothing
  bool caster;       // needs line of sight to cast
  uint32_t tint;     // 0xRRGGBB multiplied over the body; 0 = none
};
const InstanceMobDef& instanceMobDef(InstanceMob mob);
// A mob drawn with its own forge sheet instead of its body's (the client
// only; the body's rules still apply), or nullptr. The mob's tint and
// drawScale still apply on top of the sheet.
const char* instanceMobActor(InstanceMob mob);
// The layout key's mob, or None.
InstanceMob instanceMobFromKey(const char* key);

namespace Tuning {
namespace Inst {
// About 20 yards (a human, 2026-12-07): 18 m. Maps can say otherwise
// (map property aggro_range).
constexpr float AGGRO_RANGE = 990.0f;
// A pack fights together: when one member is pulled the rest join within
// this long (no instant snap, so the pull reads).
constexpr float LINK_DELAY_MS = 250.0f;
// Line of sight: sampled every this many px against blocked terrain.
constexpr float SIGHT_STEP = 20.0f;
// A hero's death adds this to the run clock (shown; no stakes yet).
constexpr float DEATH_PENALTY_S = 5.0f;
// After a run ends (won or wiped), the result stays up this long; then a
// fresh run starts at the entrance.
constexpr float RUN_RESTART_MS = 20000.0f;
// Gutter Thug: Leech Bite heals it for this share of the damage it deals.
constexpr float LEECH_SHARE = 0.5f;
// Acid Splash: a puddle where it died.
constexpr float ACID_RADIUS = 110.0f;
constexpr float ACID_MS = 4000.0f;
constexpr float ACID_DPS = 22.0f;
// Enforcer: Frenzy. Each swing adds a stack (+FRENZY_STEP attack speed),
// to FRENZY_MAX; any crowd control on it clears them.
constexpr float FRENZY_STEP = 0.08f;
constexpr int FRENZY_MAX = 10;
// Hexer: Spit, a bolt at a random hero in sight, between volleys.
constexpr float SPIT_EVERY_MS = 5000.0f;
constexpr float SPIT_DAMAGE = 18.0f;
constexpr float SPIT_RANGE = 750.0f;
// Yard Hulk: Sweeping Breath, a frontal cone, telegraphed.
constexpr float BREATH_EVERY_MS = 15000.0f;
constexpr float BREATH_WINDUP_MS = 1800.0f;
constexpr float BREATH_RANGE = 300.0f;
constexpr float BREATH_HALF_DEG = 45.0f;
constexpr float BREATH_DAMAGE = 115.0f;
// Binding Spit: roots this many random heroes (Snared, dispellable).
constexpr float BIND_EVERY_MS = 19000.0f;
constexpr int BIND_TARGETS = 2;
constexpr float BIND_MS = 6000.0f;
constexpr float BIND_RANGE = 800.0f;
// Ringleader: Blood Toll. A cast (it is CC-immune: no kick) that hits
// every hero in range and leaves a healing absorb on each.
constexpr float TOLL_EVERY_MS = 16000.0f;
constexpr float TOLL_CAST_MS = 1500.0f;
constexpr float TOLL_RANGE = 900.0f;
constexpr float TOLL_DAMAGE = 45.0f;
constexpr float TOLL_ABSORB = 80.0f;
// Hex Pylon: Unstable Pulse on every hero within 12 m. Instance 0 tuning
// (2026-12-13): it used to tick 9 every 2.5 s with no warning, an invisible
// damage over time. Now it charges for PULSE_WINDUP_MS (a ring on the
// ground) and lands PULSE_DAMAGE at once: the same damage per second, as a
// hit the healer can see coming and the crew can pre-heal (Clarity).
constexpr float PULSE_EVERY_MS = 8000.0f;
constexpr float PULSE_WINDUP_MS = 1200.0f;
constexpr float PULSE_RADIUS = 660.0f;
constexpr float PULSE_DAMAGE = 40.0f;

// Boss 1, the Iron Juggernaut (docs/design/INSTANCE_0_PLAN.md, "The
// bosses"; built as written, 2026-12-10). Target length about 2 minutes,
// two Refits. Every number here is an agent's first call, for review.
// Energy: it fills to full in JUG_ENERGY_FILL_MS; Salvage (cores dropped on
// two of the three heaps) at JUG_SALVAGE_AT, Refit at full.
constexpr float JUG_ENERGY_FILL_MS = 45000.0f;
constexpr float JUG_SALVAGE_AT = 0.7f;
// The three scrap heaps: this far from its home, at these bearings.
constexpr float JUG_HEAP_RING = 600.0f;
// Refit: it climbs its nearest heap (this long), shields itself for a share
// of its health, and holds the shield at most this long.
constexpr float JUG_CLIMB_MS = 1000.0f;
constexpr float JUG_SHIELD_SHARE = 0.15f;
constexpr float JUG_REFIT_MS = 20000.0f;
// Overclocked (refitted on a cored heap): hits harder and swings faster
// until the Refit ends.
constexpr float JUG_OVERCLOCK_DAMAGE = 1.5f;
constexpr float JUG_OVERCLOCK_SPEED = 1.35f;
// Overload Cells: one per living hero, on a ring around the heap. Standing
// in one hits that hero and tears this share of the full shield off.
constexpr float JUG_CELL_RING_MIN = 260.0f;
constexpr float JUG_CELL_RING_MAX = 420.0f;
constexpr float JUG_CELL_RADIUS = 45.0f;
constexpr float JUG_CELL_MS = 10000.0f;
constexpr float JUG_CELL_DAMAGE = 40.0f;
constexpr float JUG_CELL_TEAR = 0.25f;
// Breached: once the shield breaks, it takes more damage for a while.
constexpr float JUG_BREACHED_MS = 20000.0f;
constexpr float JUG_BREACHED_TAKEN = 1.5f;
// Piston Stomp: every hero, wherever they stand.
constexpr float JUG_STOMP_EVERY_MS = 20000.0f;
constexpr float JUG_STOMP_WINDUP_MS = 1500.0f;
constexpr float JUG_STOMP_DAMAGE = 60.0f;
// Rivet Spray: a cone at each of three random heroes.
constexpr float JUG_SPRAY_EVERY_MS = 14000.0f;
constexpr float JUG_SPRAY_WINDUP_MS = 1300.0f;
constexpr int JUG_SPRAY_TARGETS = 3;
constexpr float JUG_SPRAY_RANGE = 1000.0f;
constexpr float JUG_SPRAY_HALF_DEG = 11.0f;
constexpr float JUG_SPRAY_DAMAGE = 85.0f;
// Overdrive (Instance 0 tuning, 2026-12-13): at this share of its health the
// fight turns up. Rivet Spray, Oil Slick and Piston Stomp come this much
// sooner and hit this much harder, and a Stomp lands within a few seconds so
// the change is announced by a hit the crew can see coming. It lengthens
// nothing: it makes the last third a test, so a crew that has been losing
// heroes cannot coast.
constexpr float JUG_OVERDRIVE_AT = 0.4f;
constexpr float JUG_OVERDRIVE_RATE = 1.5f;
constexpr float JUG_OVERDRIVE_DAMAGE = 1.15f;
constexpr float JUG_OVERDRIVE_STOMP_IN_MS = 3000.0f;
// Oil Slick: a wave rolls along a line at a random hero; a hit leaves
// Corroded (Poison stacks: a damage over time a Winger dispels).
constexpr float JUG_SLICK_EVERY_MS = 17000.0f;
constexpr float JUG_SLICK_WINDUP_MS = 1600.0f;
constexpr float JUG_SLICK_RANGE = 1200.0f;
constexpr float JUG_SLICK_HALF_DEG = 7.0f;
constexpr float JUG_SLICK_DAMAGE = 45.0f;
constexpr int JUG_SLICK_CORRODED = 5;
// Hammer Arm: every Nth melee swing (Crushing Blow's rule) is a heavy hit
// on its target: the tank's defensive, the healer's attention.
constexpr float JUG_MELEE_DAMAGE = 36.0f;

// Segments 2 and 3 (INSTANCE_0_PACKS.md, built 2026-12-13). Every number
// is an agent's first call on the yard's scale, for review; not tuned.
// Brood Hexer: Venom Bolt, a hard cast (kick it) at a random hero in
// sight: damage and Poison (dispel it). Evolve, a soft channel (any crowd
// control or a kick stops it): if it finishes, its next bolt hits every
// hero in sight.
constexpr float BOLT_CAST_MS = 2000.0f;
constexpr float BOLT_COOLDOWN_MS = 7000.0f;
constexpr float BOLT_RANGE = 750.0f;
constexpr float BOLT_DAMAGE = 34.0f;
constexpr int BOLT_POISON = 3;
constexpr float EVOLVE_EVERY_MS = 18000.0f;
constexpr float EVOLVE_MS = 3000.0f;
// Chain Warden (CC-immune): Corrosive Bite, a heavy hit on its target
// (the tank's defensive), and Rattle Chains, a channel that hits every
// hero in reach once a second (the healer's cooldown).
constexpr float BITE_EVERY_MS = 11000.0f;
constexpr float BITE_WINDUP_MS = 1200.0f;
constexpr float BITE_RANGE = 170.0f;
constexpr float BITE_DAMAGE = 70.0f;
constexpr float RATTLE_EVERY_MS = 21000.0f;
constexpr float RATTLE_MS = 4000.0f;
constexpr float RATTLE_RANGE = 900.0f;
constexpr float RATTLE_DAMAGE = 12.0f;  // each second
// Bleeder: Bloodletting. A landed hit leaves a blood puddle under its
// target (at most one per Bleeder this often): the tank walks the pack out.
constexpr float BLOOD_EVERY_MS = 2500.0f;
constexpr float BLOOD_RADIUS = 75.0f;
constexpr float BLOOD_MS = 8000.0f;
constexpr float BLOOD_DPS = 16.0f;
// A puddle never lands touching a live one: between two puddles there is
// always this much clean floor (about a body's width and a half), so the way
// out of one never runs through the next. A hit that would break this
// leaves no puddle, and the Bleeder's next hit tries again.
constexpr float BLOOD_GAP = 70.0f;
// Cutter: Laced Edge, a cut on a random hero in reach and sight: a hit and
// a short bleed (Wound stacks: the healer's load).
constexpr float LACED_EVERY_MS = 6000.0f;
constexpr float LACED_RANGE = 450.0f;
constexpr float LACED_DAMAGE = 14.0f;
constexpr int LACED_WOUND = 2;
// Altar Chosen: Mass Envenom, a hard cast on every hero in reach (kick
// every one), and Toxic Surge, a channel nothing stops: every second it
// pulses every hero in reach and sweeps lines out from itself, telegraphed
// one second before they land.
constexpr float ENVENOM_CAST_MS = 2500.0f;
constexpr float ENVENOM_COOLDOWN_MS = 12000.0f;
constexpr float ENVENOM_RANGE = 900.0f;
constexpr float ENVENOM_DAMAGE = 28.0f;
constexpr int ENVENOM_POISON = 2;
constexpr float SURGE_EVERY_MS = 24000.0f;
constexpr float SURGE_MS = 5000.0f;
constexpr float SURGE_RANGE = 900.0f;
constexpr float SURGE_PULSE = 8.0f;  // every hero in reach, each second
constexpr int SURGE_LINES = 3;       // evenly spread, turning each second
constexpr float SURGE_TURN_DEG = 35.0f;
constexpr float SURGE_LINE_LENGTH = 750.0f;
constexpr float SURGE_LINE_HALF_WIDTH = 45.0f;
constexpr float SURGE_LINE_DAMAGE = 40.0f;
// Venomling: Venom Burst. Its death hits every hero in reach.
constexpr float BURST_RANGE = 700.0f;
constexpr float BURST_DAMAGE = 16.0f;

// Boss 2, the Brood Overlord (INSTANCE_0_PLAN.md, "Boss 2"; built as
// written, 2026-12-13). Target length about 2.5 minutes, two Death Coils.
// Every number is an agent's first call, for review.
// Brood Venom: ticking damage on every hero, all fight but the tethers.
constexpr float OVL_VENOM_EVERY_MS = 2000.0f;
constexpr float OVL_VENOM_DAMAGE = 5.0f;
// Toxic Atrophy: three hard casts back to back (kick each one).
constexpr float OVL_ATROPHY_EVERY_MS = 32000.0f;
constexpr int OVL_ATROPHY_CHAIN = 3;
constexpr float OVL_ATROPHY_CAST_MS = 2000.0f;
constexpr float OVL_ATROPHY_GAP_MS = 700.0f;
constexpr float OVL_ATROPHY_DAMAGE = 24.0f;
constexpr int OVL_ATROPHY_POISON = 2;
// Vindictive Lunge: a burrowing charge along a line at a random hero, then
// a venom jet frontal aimed at them from where it surfaces.
constexpr float OVL_LUNGE_EVERY_MS = 19000.0f;
constexpr float OVL_LUNGE_WINDUP_MS = 1500.0f;
constexpr float OVL_LUNGE_RANGE = 750.0f;
constexpr float OVL_LUNGE_HALF_DEG = 5.0f;
constexpr float OVL_LUNGE_DAMAGE = 40.0f;
constexpr float OVL_JET_WINDUP_MS = 1300.0f;
constexpr float OVL_JET_RANGE = 450.0f;
constexpr float OVL_JET_HALF_DEG = 30.0f;
constexpr float OVL_JET_DAMAGE = 45.0f;
constexpr int OVL_JET_POISON = 2;
// Death Coil, at these shares of its health: a tether on every hero that
// hurts until it snaps (stand this far away, or dash), at most this long.
// Then the Coil Spawn come.
constexpr float OVL_COIL_AT_1 = 0.66f;
constexpr float OVL_COIL_AT_2 = 0.33f;
constexpr float OVL_COIL_SNAP_RANGE = 520.0f;
constexpr float OVL_COIL_DASH_STEP = 22.0f;  // px in one tick: a dash
constexpr float OVL_COIL_MAX_MS = 8000.0f;
constexpr float OVL_COIL_DPS = 14.0f;
// The tether bites only after this long: time to walk out of the reach.
// From the boss's feet that walk is up to about 2.2 s (90th percentile
// over 48 seeds); before the grace the first ticks landed while every
// hero was still walking out as fast as they could.
constexpr float OVL_COIL_GRACE_MS = 2500.0f;
// Coil Spawn: five, each fixed on a random hero; damage to them is
// mirrored onto the Overlord; three cast Toxic Atrophy (a soft channel:
// a kick or crowd control stops it). After Recoil's delay the living ones
// burrow to the centre and send out shockwave lines, then are gone.
constexpr int OVL_SPAWN_COUNT = 5;
constexpr int OVL_SPAWN_CASTERS = 3;
constexpr float OVL_SPAWN_RING = 300.0f;
constexpr float OVL_MIRROR_SHARE = 0.35f;
constexpr float OVL_SPAWN_CAST_EVERY_MS = 9000.0f;
constexpr float OVL_SPAWN_CAST_MS = 2500.0f;
constexpr float OVL_SPAWN_CAST_DAMAGE = 12.0f;
constexpr float OVL_RECOIL_AFTER_MS = 25000.0f;
constexpr int OVL_RECOIL_LINES = 4;  // per Spawn
constexpr float OVL_RECOIL_WINDUP_MS = 1500.0f;
constexpr float OVL_RECOIL_RANGE = 800.0f;
constexpr float OVL_RECOIL_HALF_DEG = 4.0f;
constexpr float OVL_RECOIL_DAMAGE = 35.0f;

// Eggs (segment 2): a hero this close hatches one (pulling its pack
// hatches them all).
constexpr float EGG_STEP_RADIUS = 70.0f;

// The Slag Colossus, segment 3's mini-boss (INSTANCE_0_PACKS.md; built
// 2026-12-13). First calls, for review.
// Bound: while any Conduit Pylon stands it cannot be hurt and does not
// move or attack; the conduits are fixtures to break.
// Slag Spray: a circle on each of three random heroes; each landing hatches
// a Hatchling (Brood).
constexpr float COL_SPRAY_EVERY_MS = 14000.0f;
constexpr float COL_SPRAY_WINDUP_MS = 1400.0f;
constexpr int COL_SPRAY_TARGETS = 3;
constexpr float COL_SPRAY_RADIUS = 110.0f;
constexpr float COL_SPRAY_DAMAGE = 40.0f;
// Slag Whirls: three slow fire tornadoes wander the room once it is free.
constexpr int COL_WHIRLS = 3;
constexpr float COL_WHIRL_SPEED = 70.0f;  // px a second
constexpr float COL_WHIRL_RADIUS = 70.0f;
constexpr float COL_WHIRL_DAMAGE = 10.0f;  // each half second inside
constexpr float COL_WHIRL_LEASH = 650.0f;  // from where it was bound
// Searing Breath: a frontal on its target, telegraphed. (The plan's
// pushback is not built: nothing moves heroes yet.)
constexpr float COL_BREATH_EVERY_MS = 16000.0f;
constexpr float COL_BREATH_WINDUP_MS = 1600.0f;
constexpr float COL_BREATH_RANGE = 320.0f;
constexpr float COL_BREATH_HALF_DEG = 40.0f;
constexpr float COL_BREATH_DAMAGE = 65.0f;

// Boss 3, the Altar Fiend (INSTANCE_0_PLAN.md; built 2026-12-13). Soaks, a
// debuff cleared by taking a hit on purpose, a tank combo and moving
// hazards. First calls, for review.
// Altar Rite: four beams run from the court's corners to it; a hero
// standing in a beam's path takes it (split between whoever is there). A
// beam nobody blocks Empowers it (more damage, for a while, stacking).
constexpr float ALT_RITE_EVERY_MS = 30000.0f;  // the Hellbrand cycle's
constexpr float ALT_RITE_FIRST_MS = 22000.0f;  // after its second Sweep
constexpr float ALT_RITE_WINDUP_MS = 5000.0f;
constexpr float ALT_RITE_CORNER = 320.0f;  // corners: this far each way
constexpr float ALT_RITE_RADIUS = 55.0f;   // where to stand in a beam
constexpr float ALT_RITE_DAMAGE = 50.0f;   // split between its soakers
constexpr float ALT_EMPOWER = 0.25f;       // more damage per beam missed
constexpr float ALT_EMPOWER_MS = 20000.0f;
// Hellbrand: stacks on every hero that tick; at expiry what is left
// bursts. Flaying Sweep clears up to ALT_SWEEP_CLEARS of them.
constexpr float ALT_BRAND_EVERY_MS = 30000.0f;
constexpr float ALT_BRAND_FIRST_MS = 5000.0f;
constexpr int ALT_BRAND_STACKS = 4;  // each time
constexpr int ALT_BRAND_MAX = 12;
constexpr float ALT_BRAND_TICK = 1.0f;    // a stack, a second
constexpr float ALT_BRAND_MS = 17000.0f;  // until it bursts
constexpr float ALT_BRAND_BURST = 10.0f;  // a stack left
// Flaying Sweep: twice a Hellbrand, a wide arc. Hits hard; clears stacks.
constexpr float ALT_SWEEP_AT_1_MS = 5000.0f;  // after each Hellbrand
constexpr float ALT_SWEEP_AT_2_MS = 10500.0f;
constexpr float ALT_SWEEP_WINDUP_MS = 2000.0f;
constexpr float ALT_SWEEP_RANGE = 300.0f;
constexpr float ALT_SWEEP_HALF_DEG = 65.0f;
constexpr float ALT_SWEEP_DAMAGE = 25.0f;
constexpr int ALT_SWEEP_CLEARS = 8;
// Chop Down: three hits on its target; each leaves a puddle under them if
// they still carry Hellbrand.
constexpr float ALT_CHOP_EVERY_MS = 18000.0f;
constexpr float ALT_CHOP_FIRST_MS = 9000.0f;
constexpr float ALT_CHOP_WINDUP_MS = 1200.0f;
constexpr float ALT_CHOP_GAP_MS = 600.0f;
constexpr float ALT_CHOP_DAMAGE = 30.0f;
constexpr float ALT_CHOP_REACH = 200.0f;
constexpr float ALT_PUDDLE_RADIUS = 60.0f;
constexpr float ALT_PUDDLE_MS = 9000.0f;
constexpr float ALT_PUDDLE_DPS = 16.0f;
// Whirling Cleavers: three blades bounce around the court all fight.
constexpr int ALT_CLEAVERS = 3;
constexpr float ALT_CLEAVER_SPEED = 95.0f;
constexpr float ALT_CLEAVER_RADIUS = 45.0f;
constexpr float ALT_CLEAVER_DAMAGE = 10.0f;  // each half second inside
constexpr float ALT_CLEAVER_LEASH = 600.0f;
}  // namespace Inst
}  // namespace Tuning

}  // namespace Arena
