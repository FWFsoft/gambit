#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "Ground.h"
#include "Animatable.h"
#include "AnimationController.h"
#include "ArenaData.h"
#include "CollisionSystem.h"
#include "Item.h"
#include "MovementInput.h"
#include "config/PlayerConfig.h"

constexpr int INVENTORY_SIZE = 20;
constexpr int EQUIPMENT_WEAPON_SLOT = 0;
constexpr int EQUIPMENT_ARMOR_SLOT = 1;
constexpr int EQUIPMENT_SLOTS = 2;

struct Player : public Animatable {
  uint32_t id;
  uint32_t characterId;  // Character from selection screen (1-19)
  float x, y;
  float vx, vy;
  float health;
  // A healing absorb (an instance Ringleader's Blood Toll): heals fill this
  // up first, and only what is left over heals.
  float healAbsorb = 0.0f;
  uint8_t r, g, b;

  // Animation (shared_ptr allows Player to be copyable for remote
  // interpolation)
  std::shared_ptr<AnimationController> animationController;

  // Inventory
  ItemStack inventory[INVENTORY_SIZE];
  ItemStack equipment[EQUIPMENT_SLOTS];  // [0] = weapon, [1] = armor

  // Server-only fields
  uint32_t lastInputSequence;
  float deathTime;  // Server tick when player died (0 = alive)

  // Client-only fields
  uint32_t lastServerTick;

  // --- Arena combat state -------------------------------------------------
  // Server authoritative; the subset in PlayerState is mirrored to clients.
  float maxHealth = Config::Player::MAX_HEALTH;
  float moveSpeed = Config::Player::SPEED;
  float shield = 0.0f;
  float shieldMs = 0.0f;  // remaining shield duration
  // Who gave the shield, and with which ability slot (-1 unknown): the
  // sim's ledger credits what it absorbs to them (not replicated).
  uint32_t shieldBy = 0;
  int shieldSlot = -1;
  // Whose shield is what part of `shield` (metrics): a bigger shield over a
  // smaller one adds only the difference. Spent in proportion.
  struct ShieldPart {
    uint32_t by = 0;
    int slot = -1;
    float amount = 0.0f;
  };
  std::vector<ShieldPart> shieldParts;
  float aimX = 0.0f, aimY = 0.0f;
  uint8_t buttons = 0, prevButtons = 0;
  // Presses seen in any input packet since the last ability tick. Several
  // packets can land in one server tick; a quick tap must not be lost.
  uint8_t pressedLatch = 0, lastPacketButtons = 0;
  float cooldownMs[Arena::SLOT_COUNT] = {};
  float gcdMs = 0.0f;  // global cooldown (nine-slot kits)
  int chargeSlot = -1;        // slot being charged / channelled
  float chargeMs = 0.0f;      // time held so far
  float channelTimerMs = 0.0f;
  float actionLockMs = 0.0f;  // brief lock after a cast
  // A press made a little early (Kit::pressBufferMs): it goes off as soon as
  // it can. The newest press replaces it.
  int queuedSlot = -1;
  float queuedMs = 0.0f;
  // A cast in progress (AbilityInfo::castMs): its slot (-1 none), time so
  // far and length (Haste applied when it started).
  int castSlot = -1;
  float castMs = 0.0f;
  float castTotalMs = 0.0f;
  // A cast roots the hero; a new move order stops it. A move already held
  // when the cast began does not, until it is let go (ServerGameState).
  bool moveHeld = false;       // the last input asked to move
  bool castMoveLatch = false;  // that move was held since the cast began
  // Auto-attack (slot 0 for kits with Arena::hasAutoAttack). The client
  // names the enemy to attack each input; the server swings at it whenever
  // it is in range and the attack is ready, until the client clears it.
  uint32_t attackTargetId = 0;
  uint8_t controlFlags = 0;  // ControlFlags from the last input
  // Time left until the swing in progress releases (its hit lands). While it
  // runs the swing can be cancelled and the attack is not spent.
  float swingReleaseMs = 0.0f;
  uint32_t swingTarget = 0;  // what the swing in progress is aimed at
  uint32_t swingId = 0;      // the swing in progress (AbilitySystem's serial)
  // During an auto-attack's cast: what it was aimed at (an enemy id, or a
  // mirror zone id with castTargetIsMirror). 0 outside the cast.
  uint32_t castTargetId = 0;
  bool castTargetIsMirror = false;
  // The ally an ally-targeted ability goes to, from the input: the
  // crewmate under the cursor (body or crew frame), else the selected one;
  // 0 for none (ClientInputPacket::hoverAllyId). Server only.
  uint32_t hoverAllyId = 0;
  // The enemy the player has selected (the target plate), from the input; 0
  // for none. Set without auto-attacking it too. Server only.
  uint32_t selectedEnemyId = 0;
  // A move order during a steerable swing's wind-up (Kit::
  // swingSteeredByMoves): which way it points.
  bool swingSteered = false;
  float swingSteerX = 0.0f, swingSteerY = 0.0f;
  // Modern controls: movement is locked until the swing ends.
  float swingLockMs = 0.0f;
  // Hitstop: the swing holds on a melee hit. While it runs, cooldowns, the
  // action lock and channel rhythm stand still (movement does not, so
  // client prediction stays in step).
  float hitStopMs = 0.0f;
  // Forced motion (dash / roll / pull). Input is ignored while it runs.
  float forcedVx = 0.0f, forcedVy = 0.0f, forcedMs = 0.0f;
  bool forcedGhost = false;    // passes through enemies while dashing
  uint32_t forcedBy = 0;       // the hero whose ability moved this one
                               // (0: the game); metrics only
  float intangibleMs = 0.0f;   // cannot be hit
  float hiddenMs = 0.0f;       // enemies cannot target
  float speedMult = 1.0f;      // mirrored so prediction matches the server
  // A crewmate's speed-up outside Haste (MILES' ssh keys), while it lasts.
  float speedBoost = 0.0f, speedBoostMs = 0.0f;
  uint8_t stateFlags = 0;      // PlayerFlags, mirrored
  uint8_t resource = 0;        // kit meter (0-255)
  // Scratch state for the active kit (meaning is per character).
  float kitTimer[10] = {};
  int kitCounter[6] = {};
  uint32_t kitTarget = 0;
  // Mirrored to clients: a point the kit owns, a prop it set down, and a
  // kit-specific mode (Nyx: swarm, CRT, Arena::NyxMode).
  float kitX = 0.0f, kitY = 0.0f;
  float propX = 0.0f, propY = 0.0f;
  uint8_t kitMode = 0;
  uint8_t kitMeter = 0;  // a second kit meter, mirrored (Mina: energy)
  uint16_t kitDetail = 0;  // more kit bits, mirrored (Wade: his combination)
  // Effect lab: a training ally wounded on purpose keeps its health (until
  // healed full) instead of being topped up every tick.
  bool labWounded = false;
  // Mirrored: another player the kit is joined to (Isaac: who is blessed).
  uint32_t linkId = 0;
  // The kit holds the player in place (Nyx riding a target as a swarm):
  // input does not move them, but unlike forced motion they can still act.
  bool kitAnchored = false;
  // Which form of the ability the kit just threw (which punch, which hand).
  // Set by Kit::cast and sent with the AbilityCast event so every client
  // plays the same animation. 0 = the default form.
  uint8_t castVariant = 0;
  // Set once a death has been offered to the kit (Kit::onLethal), so a death
  // from damage over time gets the same chance as one from a hit, once.
  bool deathSeen = false;
  bool godMode = false;
  // Valthor's domain: while shelterMs runs this hero takes only shelterTaken
  // of every hit, and nothing controls or moves them. His kit renews it every
  // tick, for himself or for the ally he made Regent. Server only.
  float shelterMs = 0.0f;
  float shelterTaken = 1.0f;
  uint32_t shelterBy = 0;
  int shelterSlot = -1;
  // Times the threat this hero makes (issue #106): infusions and kits
  // raise it. The archetype's own multiplier comes on top.
  float threatBonus = 1.0f;
  // Effect-lab training ally: takes effects but never takes damage.
  bool trainingDummy = false;
  // Training's healer drill: a training ally that does take damage (and goes
  // down, and is back 3 s later), for a healer to keep alive.
  bool drillPatient = false;

  // Downed / revive
  float reviveProgress = 0.0f;
  // Soul Spent (a human, 2026-12-09): brought back by a battle rez once this
  // run; no battle rez works on them again. Kept through later deaths.
  bool soulSpent = false;

  // Infusions (suit loadout). See Infusions.h for the rules.
  // Unslotted infusion items, by genus (index genus - 1), part and grade
  // (index grade - 1).
  uint8_t infusionInventory[Arena::GENUS_COUNT][Arena::PART_COUNT]
                           [Arena::GRADE_COUNT] = {};
  Arena::Genus coreGenus = Arena::Genus::None;
  Arena::InfusionPart corePart = Arena::InfusionPart::Talon;
  uint8_t coreGrade = Arena::GRADE_RAW;
  // What fills each suit node (index = Arena::suitNode index).
  Arena::Genus nodeGenus[Arena::MAX_SUIT_NODES] = {};
  Arena::InfusionPart nodePart[Arena::MAX_SUIT_NODES] = {};
  uint8_t nodeGrade[Arena::MAX_SUIT_NODES] = {};
  // Derived from the above by Infusions::recount; never set by hand.
  uint8_t genusInTree[Arena::TREE_COUNT][Arena::GENUS_COUNT + 1] = {};
  // Highest grade of each genus in each tree (0 = none there).
  uint8_t genusGradeInTree[Arena::TREE_COUNT][Arena::GENUS_COUNT + 1] = {};
  // Part stats count the Raw infusions inside each item (Arena::gradeRawCount).
  uint8_t partsSlotted[Arena::PART_COUNT] = {};
  // Crown (G4, #125), derived by recount: Crown items of each genus (index
  // genus) and the highest Crown grade of each (0 = none).
  uint8_t crownCount[Arena::GENUS_COUNT + 1] = {};
  uint8_t crownGrade[Arena::GENUS_COUNT + 1] = {};
  // Crown state: time until each genus' Crown can fire again, and the
  // Throne pulse timer.
  float crownGateMs[Arena::GENUS_COUNT + 1] = {};
  float crownPulseMs = 0.0f;
  Arena::Genus treeAttunement[Arena::TREE_COUNT] = {};
  Arena::Genus ascendedGenus = Arena::Genus::None;
  // Genus effect state, per tree and genus: internal cooldowns/accumulators.
  float infusionTimer[Arena::TREE_COUNT][Arena::GENUS_COUNT + 1] = {};
  int infusionCounter[Arena::TREE_COUNT][Arena::GENUS_COUNT + 1] = {};
  // Refined/Exalted effect state, per tree and genus (see the map at the top
  // of Infusions.cpp).
  float gradeTimer[Arena::TREE_COUNT][Arena::GENUS_COUNT + 1] = {};
  int gradeCounter[Arena::TREE_COUNT][Arena::GENUS_COUNT + 1] = {};
  uint32_t dominateTarget = 0;  // Dominate: the enemy being counted
  // Talent state, per talent.
  float talentTimer[Arena::TALENT_COUNT] = {};
  int talentCounter[Arena::TALENT_COUNT] = {};

  // Match stats
  float scoreAccum = 0.0f;  // fractional points
  // Setup credit (#120): points a Playmaker earned from crew damage on
  // enemies they controlled or moved, and plays made (one ability use
  // catching PLAY_MIN_CAUGHT or more).
  float setupPoints = 0.0f;
  // Damage prevented: points earned keeping enemy damage off the crew,
  // and saves made (Arena::Tuning::PREVENTED_*, SAVE_*).
  float preventedPoints = 0.0f;
  uint16_t saves = 0;
  float preventWindowPoints = 0.0f;  // earned in the current cap window
  float preventWindowEndMs = 0.0f;
  // Who last healed this hero (not themselves), how much in the save
  // window, and until when; and when a save on this hero can count again.
  uint32_t recentAllyHealBy = 0;
  float recentAllyHeal = 0.0f;
  float recentAllyHealUntilMs = 0.0f;
  float saveCooldownUntilMs = 0.0f;
  uint16_t playsMade = 0;
  uint32_t playCast = 0;  // counts ability uses: a play is one use
  int32_t score = 0;
  uint16_t kills = 0;
  uint8_t deaths = 0;
  bool ready = false;
  int scrapCarried = 0;  // picked up, not yet banked at the ship or spent

  // Level of the `genus` effect in `tree`: how many infusions of that genus
  // fill the tree's nodes (0 = none). Apex Mutation adds one for the core's
  // genus.
  int infusionLevel(Arena::Genus genus, Arena::InfusionTree tree) const {
    int g = static_cast<int>(genus);
    if (g < 1 || g > Arena::GENUS_COUNT) return 0;
    int level = genusInTree[static_cast<int>(tree)][g];
    if (level > 0 && genus == coreGenus &&
        hasTalent(Arena::Talent::ApexMutation)) {
      level++;
    }
    return level;
  }
  // Highest grade of `genus` slotted in `tree` (0 = none). The player has
  // that genus's effect for this grade and every grade below it.
  int infusionGrade(Arena::Genus genus, Arena::InfusionTree tree) const {
    int g = static_cast<int>(genus);
    if (g < 1 || g > Arena::GENUS_COUNT) return 0;
    return genusGradeInTree[static_cast<int>(tree)][g];
  }
  Arena::SuitSlots suitSlots() const {
    Arena::SuitSlots suit;
    suit.core = coreGenus;
    suit.coreGrade = coreGrade;
    suit.nodeGenus = nodeGenus;
    suit.nodeGrade = nodeGrade;
    suit.archetype = Arena::suitArchetype(characterId);
    return suit;
  }
  bool hasTalent(Arena::Talent talent) const {
    return nodeGenus[static_cast<int>(talent)] != Arena::Genus::None;
  }

  Player()
      : id(0),
        characterId(0),
        x(0),
        y(0),
        vx(0),
        vy(0),
        health(Config::Player::MAX_HEALTH),
        r(255),
        g(255),
        b(255),
        animationController(std::make_shared<AnimationController>()),
        lastInputSequence(0),
        deathTime(0.0f),
        lastServerTick(0) {}

  // Helper methods
  bool isDead() const { return health <= 0.0f; }
  bool isAlive() const { return health > 0.0f; }

  // Inventory helper methods
  int findEmptySlot() const {
    for (int i = 0; i < INVENTORY_SIZE; i++) {
      if (inventory[i].isEmpty()) {
        return i;
      }
    }
    return -1;
  }

  int findItemStack(uint32_t itemId) const {
    for (int i = 0; i < INVENTORY_SIZE; i++) {
      if (inventory[i].itemId == itemId && !inventory[i].isEmpty()) {
        return i;
      }
    }
    return -1;
  }

  bool hasEquippedWeapon() const {
    return !equipment[EQUIPMENT_WEAPON_SLOT].isEmpty();
  }
  bool hasEquippedArmor() const {
    return !equipment[EQUIPMENT_ARMOR_SLOT].isEmpty();
  }

  // Animatable interface implementation
  AnimationController* getAnimationController() override {
    return animationController.get();
  }

  const AnimationController* getAnimationController() const override {
    return animationController.get();
  }

  float getVelocityX() const override { return vx; }

  float getVelocityY() const override { return vy; }
};

struct MovementModifiers {
  float speedMultiplier;  // From effects (Slow/Haste)
  bool canMove;           // From effects (Stunned/Snared)

  MovementModifiers() : speedMultiplier(1.0f), canMove(true) {}
  MovementModifiers(float speed, bool move)
      : speedMultiplier(speed), canMove(move) {}
};

inline void applyInput(
    Player& player, const MovementInput& input,
    const MovementModifiers& modifiers = MovementModifiers()) {
  // Check if player can move (stunned, snared, grappled)
  if (!modifiers.canMove) {
    player.vx = 0.0f;
    player.vy = 0.0f;
    return;
  }

  float dx = 0, dy = 0;

  // Simple orthogonal movement in isometric world space
  // worldX/worldY are already screen-space isometric coordinates from
  // gridToWorld
  if (input.moveUp) {
    dy -= 1;  // Up on screen = decrease worldY
  }
  if (input.moveRight) {
    dx += 1;  // Right on screen = increase worldX
  }
  if (input.moveDown) {
    dy += 1;  // Down on screen = increase worldY
  }
  if (input.moveLeft) {
    dx -= 1;  // Left on screen = decrease worldX
  }
  if (input.dirX != 0.0f || input.dirY != 0.0f) {
    dx = input.dirX;
    dy = input.dirY;
  }

  float len = std::sqrt(dx * dx + dy * dy);
  if (len > 0) {
    dx /= len;
    dy /= len;
  }

  float effectiveSpeed = player.moveSpeed * modifiers.speedMultiplier;
  player.vx = dx * effectiveSpeed;
  player.vy = dy * effectiveSpeed;

  // Update animation state based on new velocity
  if (player.animationController) {
    player.animationController->updateAnimationState(player.vx, player.vy);
  }

  // Calculate new position
  float oldX = player.x;
  float oldY = player.y;
  float newX = player.x + player.vx * input.deltaTime / 1000.0f;
  float newY = player.y + player.vy * input.deltaTime / 1000.0f;

  // Check collision if system is provided
  if (input.collisionSystem != nullptr) {
    input.collisionSystem->checkMovement(oldX, oldY, newX, newY,
                                         Config::Player::RADIUS);
  }

  player.x = newX;
  player.y = newY;

  if (input.leashRadius > 0.0f) {
    const float lx = player.x - input.leashX;
    const float ly = player.y - input.leashY;
    const float d = Ground::dist(0.0f, 0.0f, lx, ly);  // the ring as drawn
    if (d > input.leashRadius) {
      const float k = input.leashRadius / d;
      player.x = input.leashX + lx * k;
      player.y = input.leashY + ly * k;
    }
  }

  // Clamp to diamond-shaped isometric map bounds
  // For isometric diamond: |x/maxX| + |y/maxY| <= 1
  float halfWidth = input.worldWidth / 2.0f;
  float halfHeight = input.worldHeight / 2.0f;

  // Check if player is outside the diamond
  if (halfWidth > 0 && halfHeight > 0) {
    float normX = std::abs(player.x) / halfWidth;
    float normY = std::abs(player.y) / halfHeight;

    if (normX + normY > 1.0f) {
      // Player is outside diamond, clamp to diamond edge
      // Project back onto the diamond boundary
      float scale = 1.0f / (normX + normY);
      player.x *= scale;
      player.y *= scale;
    }
  }
}
