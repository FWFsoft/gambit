#include "ClientPrediction.h"

#include <chrono>
#include <cmath>

#include "AimedCast.h"
#include "ArenaClient.h"
#include "ArenaMinimap.h"
#include "Camera.h"
#include "CharacterRegistry.h"
#include "CharacterSelectionState.h"
#include "DamageNumberSystem.h"
#include "GameStateManager.h"
#include "ItemRegistry.h"
#include "KeyCapture.h"
#include "Logger.h"
#include "NetworkClient.h"
#include "PadAim.h"
#include "PadState.h"
#include "config/PlayerConfig.h"
#include "config/ScreenConfig.h"

namespace {
// Movement modifiers the server last reported for the local player. Using
// the same numbers keeps prediction in step with slows, hastes and roots.
MovementModifiers modifiersFor(const Player& player) {
  bool rooted = (player.stateFlags & PlayerFlags::Rooted) != 0;
  return MovementModifiers(player.speedMult, !rooted);
}

// The lobby leash, as the server applies it (ServerGameState::processClientInput).
void leashFor(const ArenaClient* arena, MovementInput& input) {
  if (!arena || !arena->hasMatch() ||
      arena->phase() != Arena::MatchPhase::Lobby) {
    return;
  }
  input.leashX = arena->match().shipX;
  input.leashY = arena->match().shipY;
  input.leashRadius = Arena::Tuning::LOBBY_LEASH_RADIUS;
}
}  // namespace

ClientPrediction::ClientPrediction(NetworkClient* client,
                                   uint32_t localPlayerId,
                                   const WorldConfig& world)
    : client(client),
      localPlayerId(localPlayerId),
      worldWidth(world.width),
      worldHeight(world.height),
      collisionSystem(world.collisionSystem),
      localInputSequence(0),
      sentCharacterSelection(false) {
  // Initialize local player
  localPlayer.id = localPlayerId;
  localPlayer.x =
      Config::Player::DEFAULT_SPAWN_X;  // Default (will be updated by server)
  localPlayer.y = Config::Player::DEFAULT_SPAWN_Y;
  localPlayer.vx = 0.0f;
  localPlayer.vy = 0.0f;
  localPlayer.health = Config::Player::MAX_HEALTH;
  localPlayer.r = 255;
  localPlayer.g = 255;
  localPlayer.b = 255;

  // Subscribe to local input events
  EventBus::instance().subscribe<LocalInputEvent>(
      [this](const LocalInputEvent& e) { onLocalInput(e); });

  // A crew frame clicked (ArenaCrewHud, #89 D2) selects that ally (D1).
  EventBus::instance().subscribe<AllyFrameClickedEvent>(
      [this](const AllyFrameClickedEvent& e) { selectAlly(e.playerId); });

  // Subscribe to network packet events
  EventBus::instance().subscribe<NetworkPacketReceivedEvent>(
      [this](const NetworkPacketReceivedEvent& e) {
        onNetworkPacketReceived(e);
      });
}

void ClientPrediction::sendToServer(const std::vector<uint8_t>& data) {
  client->send(data);
}

void ClientPrediction::onLocalInput(const LocalInputEvent& e) {
  // The cursor's world position is its offset from whatever the screen is
  // centred on: the local player while the camera follows them (exact, even
  // between rendered frames), the camera itself once it has been unlocked.
  float zoom = Config::Screen::WORLD_ZOOM;
  const TerrainGrid* terrain =
      collisionSystem ? collisionSystem->getTerrain() : nullptr;
  auto lift = [terrain](float x, float y) {
    return terrain ? terrain->liftAt(x, y) : 0.0f;
  };
  float viewX = localPlayer.x;
  float viewY = localPlayer.y - lift(localPlayer.x, localPlayer.y);
  if (camera) {
    zoom = camera->zoom;
    if (!camera->isFollowing()) {
      viewX = camera->x;
      viewY = camera->y;
    }
  }
  if (e.padAim) {
    // Controller: the stick points away from the hero, wherever the camera is.
    aimX = localPlayer.x + e.padAimX;
    aimY = localPlayer.y + e.padAimY;
    PadState::aimDirX = e.padAimX;
    PadState::aimDirY = e.padAimY;
    // An ability that picks an ally goes to the one the stick points at,
    // not the one nearest the reticle (the HUD chose and marked them).
    if (PadState::allyAimed && (e.buttons & PadState::allyButtons) != 0) {
      aimX = PadState::allyX;
      aimY = PadState::allyY;
    }
    groundX = aimX;  // with a controller, walking goes to the aim point
    this->groundY = aimY;
  } else {
    aimX = viewX + (e.mouseX - Config::Screen::WIDTH / 2.0f) / zoom;
    // The ground under the cursor is drawn lifted by its height: find the
    // spot whose lifted image is under the cursor (converges in a few steps
    // on slopes this gentle).
    const float flatY = viewY + (e.mouseY - Config::Screen::HEIGHT / 2.0f) / zoom;
    float groundY = flatY;
    for (int i = 0; i < 3; i++) groundY = flatY + lift(aimX, groundY);
    aimY = groundY + AIM_HEIGHT;
    // Walking goes to the ground under the cursor itself; AIM_HEIGHT is for
    // picking out bodies.
    groundX = aimX;
    this->groundY = groundY;
    // Shift targets a mirror globally. Minimap coordinates are already ground
    // coordinates: neither camera zoom nor terrain lift / AIM_HEIGHT applies.
    if (arena && arena->hasMatch() &&
        localPlayer.characterId == Arena::CharacterId::Kade &&
        (e.buttons & InputButtons::Mobility) != 0 &&
        ArenaMinimap::contains(e.mouseX, e.mouseY)) {
      const auto map = arenaMinimap(arena->match(), localPlayer.x, localPlayer.y,
                                    arena->zones());
      aimX = map.worldX(e.mouseX);
      aimY = map.worldY(e.mouseY);
    }
  }
  localPlayer.aimX = aimX;
  localPlayer.aimY = aimY;

  ClientInputPacket packet;
  packet.moveLeft = e.moveLeft;
  packet.moveRight = e.moveRight;
  packet.moveUp = e.moveUp;
  packet.moveDown = e.moveDown;
  steer(e, packet);
  heldHoverAlly = packet.hoverAllyId;
  packet.selectedEnemyId = selection.isEnemy ? selection.id : 0;
  if (KeyCapture::holdsHero) {
    // Typing at a terminal: he stands still, and does not walk off to an old
    // click when the line is done.
    packet.moveLeft = packet.moveRight = packet.moveUp = packet.moveDown =
        false;
    packet.moveX = packet.moveY = 0;
    if (order.kind != Orders::Kind::Attack) order = Orders::Order{};
  }

  LocalInputEvent inputCopy = e;
  inputCopy.inputSequence = localInputSequence++;
  inputCopy.moveLeft = packet.moveLeft;
  inputCopy.moveRight = packet.moveRight;
  inputCopy.moveUp = packet.moveUp;
  inputCopy.moveDown = packet.moveDown;
  inputCopy.moveX = packet.moveX;
  inputCopy.moveY = packet.moveY;

  // Predict movement only when the server would also move us: alive, in the
  // match, and not mid-dash.
  bool canPredict = localPlayer.isAlive() && localPlayer.characterId != 0 &&
                    (localPlayer.stateFlags & PlayerFlags::MoveLocked) == 0;
  // Kade's leap winding up: the server holds him still and takes a move
  // click as the leap's direction, so do not walk him here meanwhile.
  if (arena && localPlayer.characterId == Arena::CharacterId::Kade) {
    auto me = arena->players().find(localPlayerId);
    if (me != arena->players().end() && me->second.swingHoldMs > 0.0f &&
        me->second.castVariant == Arena::KadeMode::LeapShot) {
      canPredict = false;
    }
  }
  if (canPredict) {
    MovementInput input(inputCopy.moveLeft, inputCopy.moveRight,
                        inputCopy.moveUp, inputCopy.moveDown, 16.67f,
                        worldWidth, worldHeight, collisionSystem);
    leashFor(arena, input);
    input.setAnalog(inputCopy.moveX, inputCopy.moveY);
    applyInput(localPlayer, input, modifiersFor(localPlayer));

    inputHistory.push_back(inputCopy);
    if (inputHistory.size() > 60) {
      inputHistory.pop_front();
    }
  } else {
    inputHistory.clear();
  }

  // Inputs are sent even while dead so aim and buttons stay current.
  packet.inputSequence = inputCopy.inputSequence;
  packet.buttons = e.buttons;
  packet.aimX = aimX;
  packet.aimY = aimY;
  if (!e.padAim &&
      ((localPlayer.characterId == Arena::CharacterId::Eliana &&
        (e.buttons & InputButtons::Mobility)) ||
       // The portal and the domain (Shift+Q, Shift+D) go on the ground.
       (localPlayer.characterId == Arena::CharacterId::Valthor &&
        (e.buttons & InputButtons::Mobility)) ||
       // Chain Drag goes where its cone was drawn.
       (localPlayer.characterId == Arena::CharacterId::Volgore &&
        (e.buttons & AimedCast::CHORD) == AimedCast::CHORD))) {
    packet.aimX = groundX;
    packet.aimY = groundY;
  }
  // Heroes with an auto-attack: their LMB button means only what steer
  // decided this frame (an attack-move cast, at the clicked point).
  // A cast held down (Kade turning his mirror's glass) keeps the button
  // and follows the cursor until LMB comes up.
  if (Arena::hasAutoAttack(localPlayer.characterId)) {
    packet.buttons &= static_cast<uint8_t>(~InputButtons::Primary);
    if (castPrimary) {
      packet.buttons |= InputButtons::Primary;
      packet.aimX = castAimX;
      packet.aimY = castAimY;
      castHolding = e.lmbHeld;
    } else if (castHolding && e.lmbHeld) {
      packet.buttons |= InputButtons::Primary;
      packet.aimX = groundX;
      packet.aimY = groundY;
    } else {
      castHolding = false;
    }
  }
  castPrimary = false;
  client->send(serialize(packet));
}

std::vector<Orders::Foe> ClientPrediction::visibleFoes() const {
  std::vector<Orders::Foe> foes;
  if (!arena) return foes;
  constexpr uint8_t DEAD = 3;  // EnemyState::Dead
  for (const auto& [id, view] : arena->enemies()) {
    if (!view.hasPosition || view.dying || view.state.state == DEAD ||
        view.state.health <= 0.0f) {
      continue;
    }
    // Held by someone (El Presidente's grapple): not a target of its own.
    if ((view.state.flags & EnemyFlags::Grappled) != 0) continue;
    // A Warden's prisoner is not an enemy (issue #108); an instance mob on
    // its body (the Venomling) is.
    if (Arena::isPrisoner(static_cast<Arena::EnemyKind>(view.state.type)) &&
        view.state.mob == 0) {
      continue;
    }
    float radius =
        Arena::enemyDef(static_cast<Arena::EnemyKind>(view.state.type)).radius;
    foes.push_back({id, view.x, view.y, radius});
  }
  return foes;
}

uint32_t ClientPrediction::allyAt(float x, float y) const {
  if (!arena) return 0;
  // The same body picking as enemies, at a hero's size.
  std::vector<Orders::Foe> crew;
  for (const auto& [id, view] : arena->players()) {
    if ((id == localPlayerId &&
         localPlayer.characterId != Arena::CharacterId::Stitches) ||
        view.state.characterId == 0 || !view.hasPosition) {
      continue;
    }
    crew.push_back({id, view.x, view.y, Arena::Tuning::PLAYER_RADIUS});
  }
  return Orders::pickFoe(crew, x, y);
}

std::vector<Arena::KadeMode::ChainPoint> ClientPrediction::ownMirrorPoints()
    const {
  std::vector<Arena::KadeMode::ChainPoint> points;
  if (!arena) return points;
  for (const ArenaClient::Zone& zone : arena->zones()) {
    if (zone.variant == Arena::KadeMode::MirrorZone &&
        zone.ownerId == localPlayerId) {
      points.push_back({zone.x, zone.y});
    }
  }
  return points;
}

void ClientPrediction::selectAlly(uint32_t playerId) {
  selection = Selection{playerId, false};
}

void ClientPrediction::steer(const LocalInputEvent& e,
                             ClientInputPacket& packet) {
  using Orders::Click;
  Click clicked = static_cast<Click>(e.order);
  // A controller's attack trigger, pressed: the modern LMB.
  const bool padPrimary = e.padAim && (e.buttons & InputButtons::Primary) != 0;
  if (padPrimary && !padPrimaryHeld && clicked == Click::None) {
    clicked = Click::Primary;
  }
  padPrimaryHeld = padPrimary;
  const bool alive = localPlayer.isAlive() && localPlayer.characterId != 0;
  if (e.modernControls != modern) {
    modern = e.modernControls;
    order = Orders::Order{};
    attackTarget = 0;
  }
  armed = e.attackMoveArmed;
  aiming = e.castArmed;
  packet.controlFlags = modern ? ControlFlags::Modern : 0;
  packet.moveX = packet.moveY = 0;
  packet.attackTargetId = 0;

  const std::vector<Orders::Foe> foes = visibleFoes();

  // The minimap is a second view of the ground: RMB there walks to that
  // spot (A-click attack-moves there). Nothing on it is picked.
  const bool onMinimap = arena && arena->hasMatch() &&
                         ArenaMinimap::contains(e.mouseX, e.mouseY);
  float destX = groundX, destY = groundY;
  if (onMinimap) {
    const auto map = arenaMinimap(arena->match(), localPlayer.x, localPlayer.y,
                                  arena->zones());
    destX = map.worldX(e.mouseX);
    destY = map.worldY(e.mouseY);
  }
  // What the cursor is on: its body, not just its feet. The same pick is
  // highlighted (ArenaView) and used by the clicks below.
  hoverFoe = onMinimap ? 0 : Orders::pickFoe(foes, groundX, groundY);
  hoverAlly = (onMinimap || hoverFoe != 0) ? 0 : allyAt(groundX, groundY);
  // An ally-targeted ability (a heal) goes to the crewmate under the cursor:
  // their body, or their crew frame. Else the selected crewmate, marked as
  // only selected (something under the cursor, like Isaac's lantern, comes
  // first). Never "the ally nearest the cursor".
  {
    const double now = std::chrono::duration<double>(
                           std::chrono::steady_clock::now().time_since_epoch())
                           .count();
    uint32_t ally = hoverAlly;
    if (frameHover != 0 && now - frameHoverAt < 0.1) ally = frameHover;
    if (ally == 0 && selection.id != 0 && !selection.isEnemy)
      ally = selection.id | HOVER_ALLY_SELECTED;
    packet.hoverAllyId = ally;
  }
  // Kade: one of his mirrors under the cursor is a target too (his shot
  // bounces off it into the nearest enemy). Mirrors go into the orders'
  // target list with MIRROR_TARGET set on their zone id.
  std::vector<Orders::Foe> targets = foes;
  hoverMirror = 0;
  if (arena && localPlayer.characterId == Arena::CharacterId::Kade) {
    for (const ArenaClient::Zone& zone : arena->zones()) {
      if (zone.variant != Arena::KadeMode::MirrorZone ||
          zone.ownerId != localPlayerId) {
        continue;
      }
      targets.push_back({zone.id | MIRROR_TARGET, zone.x, zone.y, zone.radius});
      if (!onMinimap && hoverFoe == 0 &&
          Orders::distance(groundX, groundY, zone.x, zone.y) <=
              zone.radius + Orders::PICK_SLOP) {
        hoverMirror = zone.id | MIRROR_TARGET;
      }
    }
  }
  const bool support =
      Arena::canAutoAttackAllies(localPlayer.characterId, localPlayer.resource);
  if (support && arena) {
    for (const auto& [id, view] : arena->players()) {
      if (view.hasPosition && view.state.characterId &&
          view.state.health > 0.0f) {
        targets.push_back(
            {id | ALLY_TARGET, view.x, view.y, Arena::Tuning::PLAYER_RADIUS});
      }
    }
  }
  const uint32_t allyTarget =
      support && hoverAlly && Orders::findFoe(targets, hoverAlly | ALLY_TARGET)
          ? hoverAlly | ALLY_TARGET
          : 0;
  // A selected enemy that died or went out of sight is let go; so is an
  // ally who left.
  if (selection.id != 0) {
    bool present =
        selection.isEnemy
            ? Orders::findFoe(foes, selection.id) != nullptr
            : arena && arena->players().count(selection.id) != 0;
    if (!present) selection = Selection{};
  }

  // Tab, in both schemes: the next enemy near the hero.
  if (clicked == Click::CycleTarget) {
    uint32_t current = selection.isEnemy ? selection.id : 0;
    uint32_t next = Orders::cycleFoe(foes, localPlayer.x, localPlayer.y,
                                     current, TAB_REACH);
    if (next != 0) selection = Selection{next, true};
  }

  if (!alive) {
    order = Orders::Order{};
    attackTarget = 0;
    return;
  }

  const float range =
      Arena::attackRange(localPlayer.characterId, localPlayer.resource);
  const bool attackMoveCasts =
      Arena::attackMoveCasts(localPlayer.characterId, localPlayer.resource);
  auto mark = [this](float x, float y, bool attack) {
    click.x = x;
    click.y = y;
    click.attack = attack;
    click.serial++;
  };
  const uint32_t selectedFoe = selection.isEnemy ? selection.id : 0;

  const bool relicChord =
      localPlayer.characterId == Arena::CharacterId::Fagan &&
      (e.buttons & InputButtons::Secondary) &&
      (clicked == Click::Primary || clicked == Click::AttackMove);
  if (relicChord) {
    castPrimary = true;
    castAimX = groundX;
    castAimY = groundY;
  }
  if (modern) {
    // WASD walks. LMB attacks the enemy under the cursor, else the selected
    // one, else the one nearest the hero within reach, and selects it. The
    // attack stays on until it dies or gets well away; Tab moves it to the
    // next enemy.
    if (clicked == Click::Primary && range > 0.0f && !relicChord) {
      uint32_t foe = allyTarget ? allyTarget : hoverFoe;
      if (foe == 0) foe = selectedFoe;
      if (foe == 0) {
        foe = Orders::nearestFoe(foes, localPlayer.x, localPlayer.y,
                                 range + Arena::Tuning::ATTACK_MOVE_ACQUIRE);
      }
      attackTarget = foe;
      if (foe != 0)
        selection = Selection{foe & ~ALLY_TARGET, (foe & ALLY_TARGET) == 0};
    }
    if (clicked == Click::CycleTarget && attackTarget != 0 &&
        selectedFoe != 0) {
      attackTarget = selectedFoe;
    }
    const Orders::Foe* locked = Orders::findFoe(targets, attackTarget);
    if (!locked ||
        Orders::distance(localPlayer.x, localPlayer.y, locked->x, locked->y) -
                locked->radius >
            range + Orders::ATTACK_MOVE_LEASH) {
      attackTarget = 0;
    }
    packet.attackTargetId = attackTarget & ~ALLY_TARGET;
    if (attackTarget & ALLY_TARGET)
      packet.controlFlags |= ControlFlags::TargetAlly;
    return;
  }

  // Classic: clicks give orders, the orders steer. Attacking something
  // selects it too, so the target plate follows the fight.
  switch (clicked) {
    case Click::Smart: {
      uint32_t foe =
          hoverFoe != 0 ? hoverFoe : (allyTarget ? allyTarget : hoverMirror);
      order = foe != 0 ? Orders::attack(foe) : Orders::moveTo(destX, destY);
      if (hoverFoe != 0) selection = Selection{foe, true};
      mark(destX, destY, foe != 0);
      break;
    }
    case Click::MoveHold:
      // Dragging the move point: a new path only once it has moved a bit.
      if (order.kind == Orders::Kind::Move &&
          Orders::distance(order.x, order.y, destX, destY) > 24.0f) {
        order.x = destX;
        order.y = destY;
        order.bestDist = 1e9f;
        order.stalledTicks = 0;
      }
      break;
    case Click::AttackMove: {
      if (relicChord) break;
      if (attackMoveCasts && !allyTarget) {
        // Not a walk: the hero's own cast at that point (Kade's mirror, El
        // Presidente's throw), sent as a press of the LMB button.
        castPrimary = true;
        castAimX = destX;
        castAimY = destY;
        mark(destX, destY, true);
        break;
      }
      uint32_t foe = allyTarget ? allyTarget : hoverFoe;
      order = foe != 0 ? Orders::attack(foe)
                       : Orders::attackMoveTo(destX, destY);
      if (foe != 0)
        selection = Selection{foe & ~ALLY_TARGET, (foe & ALLY_TARGET) == 0};
      mark(destX, destY, true);
      break;
    }
    case Click::Primary: {
      // League: LMB selects (an enemy, or an ally), ground clears it. A
      // click on the minimap is not a click on the ground.
      if (onMinimap) break;
      uint32_t foe = hoverFoe;
      uint32_t ally = hoverAlly;
      if (foe != 0) {
        selection = Selection{foe, true};
      } else if (ally != 0) {
        selection = Selection{ally, false};
      } else {
        selection = Selection{};
      }
      break;
    }
    case Click::Stop:
      order = Orders::Order{};
      break;
    case Click::CycleTarget:
    case Click::None:
      break;
  }
  // Forced motion (a dash) carries the hero; the order resumes after it.
  // Walks go around the ship, rocks and cliffs.
  if (!walkBlocker && collisionSystem) {
    walkBlocker = std::make_unique<WalkBlocker>(
        collisionSystem, Config::Player::RADIUS + PATH_CLEARANCE);
  }
  Path::BlockedFn blocked;
  if (walkBlocker) {
    blocked = [this](float x, float y) { return (*walkBlocker)(x, y); };
  }
  // Kade: an enemy a chain of his mirrors reaches is in range.
  Orders::ReachFn reach;
  if (localPlayer.characterId == Arena::CharacterId::Kade) {
    std::vector<Arena::KadeMode::ChainPoint> points = ownMirrorPoints();
    if (!points.empty()) {
      reach = [points](const Orders::Foe& foe, float x, float y) {
        std::vector<int> path;
        return Arena::KadeMode::mirrorChain(x, y, foe.x, foe.y, foe.radius,
                                            points,
                                            Arena::Tuning::KADE_SHOT_RANGE,
                                            path);
      };
    }
  }
  Orders::Steer steering =
      Orders::step(order, localPlayer.x, localPlayer.y, range,
                   order.kind == Orders::Kind::AttackMove ? foes : targets,
                   walkBlocker ? &blocked : nullptr, reach ? &reach : nullptr,
                   Arena::swingsOnGround(localPlayer.characterId,
                                         localPlayer.resource));
  if (arena) {
    auto me = arena->players().find(localPlayerId);
    if (me != arena->players().end() && me->second.swingHoldMs > 0.0f) {
      Orders::holdForSwing(order, steering);
    }
  }
  packet.moveX = MovementInput::toPacketAxis(steering.dirX);
  packet.moveY = MovementInput::toPacketAxis(steering.dirY);
  // A tiny steer would quantise to nothing: nudge it so it still moves.
  if (steering.moving() && packet.moveX == 0 && packet.moveY == 0) {
    packet.moveX = steering.dirX >= 0.0f ? 1 : -1;
  }
  packet.moveLeft = packet.moveRight = packet.moveUp = packet.moveDown = false;
  // Starting on a new enemy selects it, so its rim marks what you are
  // hitting (attack-move pickups included). Not a mirror.
  const bool mirror = (steering.attackTargetId & MIRROR_TARGET) != 0;
  const bool ally = (steering.attackTargetId & ALLY_TARGET) != 0;
  if (steering.attackTargetId != 0 && !mirror &&
      steering.attackTargetId != attackTarget) {
    selection = Selection{steering.attackTargetId & ~ALLY_TARGET, !ally};
  }
  attackTarget = steering.attackTargetId;
  packet.attackTargetId = attackTarget & ~(MIRROR_TARGET | ALLY_TARGET);
  if (ally) packet.controlFlags |= ControlFlags::TargetAlly;
  if (mirror) packet.controlFlags |= ControlFlags::TargetMirror;
}

void ClientPrediction::resetCharacterSelection() {
  sentCharacterSelection = false;
  localPlayer.characterId = 0;
  CharacterSelectedPacket leave;
  leave.characterId = 0;
  client->send(serialize(leave));
}

void ClientPrediction::resetForReconnect() {
  worldItems.clear();
  objectives.clear();
  hasShip = false;
  inputHistory.clear();
  // The server counts a returning client's inputs from zero again.
  localInputSequence = 0;
  receivedLocalPlayerId = false;
  sentCharacterSelection = false;
  selection = Selection{};
  order = Orders::Order{};
  attackTarget = 0;
  armed = false;
  castPrimary = false;
  castHolding = false;
  padPrimaryHeld = false;
  hoverFoe = hoverAlly = hoverMirror = frameHover = 0;
}

void ClientPrediction::onNetworkPacketReceived(
    const NetworkPacketReceivedEvent& e) {
  if (e.size == 0) return;

  PacketType type = static_cast<PacketType>(e.data[0]);

  // The ship's tier decides which hull footprint is solid; predict against
  // the same one the server uses.
  // On maps with several landing sites, only the hull the ship stands in is
  // solid: the one nearest it.
  if (type == PacketType::MatchState && collisionSystem) {
    MatchStatePacket match = deserializeMatchState(e.data, e.size);
    collisionSystem->setHullTier(match.shipTier);
    collisionSystem->placeHullNear(match.shipX, match.shipY);
    collisionSystem->setDoorsOpen(match.doorsOpen);  // instance doors
    return;
  }

  if (type == PacketType::StateUpdate) {
    StateUpdatePacket stateUpdate = deserializeStateUpdate(e.data, e.size);
    reconcile(stateUpdate);

    // Send character selection to server after first state update (ensures
    // connection is established)
    if (!sentCharacterSelection &&
        CharacterSelectionState::instance().hasSelection()) {
      uint32_t selectedId =
          CharacterSelectionState::instance().getSelectedCharacterId();
      const CharacterDefinition* character =
          CharacterRegistry::instance().getCharacter(selectedId);

      if (character) {
        CharacterSelectedPacket charPacket;
        charPacket.characterId = selectedId;
        client->send(serialize(charPacket));
        Logger::info("Sent character selection to server: " + character->name +
                     " (ID: " + std::to_string(selectedId) + ")");
        sentCharacterSelection = true;
      }
    }
  } else if (type == PacketType::CharacterSelected && e.clientId == 0 &&
             e.size == 5) {
    const auto result = deserializeCharacterSelected(e.data, e.size);
    auto& selection = CharacterSelectionState::instance();
    if (sentCharacterSelection && selection.hasSelection() &&
        result.characterId == 0) {
      selection.reset();
      sentCharacterSelection = false;
      localPlayer.characterId = 0;
      GameStateManager::instance().transitionTo(GameState::CharacterSelect);
    }
  } else if (type == PacketType::PlayerJoined && e.clientId == 0) {
    PlayerJoinedPacket packet = deserializePlayerJoined(e.data, e.size);

    // The server sends the connecting client's own join packet first.
    if (!receivedLocalPlayerId) {
      receivedLocalPlayerId = true;
      localPlayerId = packet.playerId;
      localPlayer.id = packet.playerId;

      // DON'T override r,g,b from server if we have a character selection
      if (!CharacterSelectionState::instance().hasSelection()) {
        localPlayer.r = packet.r;
        localPlayer.g = packet.g;
        localPlayer.b = packet.b;
        Logger::info("Local player ID: " + std::to_string(localPlayerId) +
                     ", color: " + std::to_string(packet.r) + "," +
                     std::to_string(packet.g) + "," + std::to_string(packet.b));
      } else {
        Logger::info("Local player ID: " + std::to_string(localPlayerId) +
                     ", color preserved from character selection");
      }
    }
  } else if (type == PacketType::PlayerDied) {
    PlayerDiedPacket packet = deserializePlayerDied(e.data, e.size);
    if (packet.playerId == localPlayerId) {
      Logger::info("Local player died");
      // Death state will be reconciled via StateUpdate packets
    }
  } else if (type == PacketType::PlayerRespawned) {
    PlayerRespawnedPacket packet = deserializePlayerRespawned(e.data, e.size);
    if (packet.playerId == localPlayerId) {
      Logger::info("Local player respawned at (" + std::to_string(packet.x) +
                   ", " + std::to_string(packet.y) + ")");
      // Clear input history since we teleported
      inputHistory.clear();
      // Position and health will be reconciled via StateUpdate packets
    }
  } else if (type == PacketType::InventoryUpdate) {
    InventoryUpdatePacket packet = deserializeInventoryUpdate(e.data, e.size);
    if (packet.playerId == localPlayerId) {
      // Update local player inventory
      for (int i = 0; i < INVENTORY_SIZE; i++) {
        localPlayer.inventory[i].itemId = packet.inventory[i].itemId;
        localPlayer.inventory[i].quantity = packet.inventory[i].quantity;
      }

      // Update local player equipment
      for (int i = 0; i < EQUIPMENT_SLOTS; i++) {
        localPlayer.equipment[i].itemId = packet.equipment[i].itemId;
        localPlayer.equipment[i].quantity = packet.equipment[i].quantity;
      }

      Logger::info("Inventory updated from server");
    }
  } else if (type == PacketType::ItemSpawned) {
    ItemSpawnedPacket packet = deserializeItemSpawned(e.data, e.size);

    WorldItem worldItem(packet.worldItemId, packet.itemId, packet.x, packet.y,
                        0.0f);
    worldItems[packet.worldItemId] = worldItem;

    Logger::debug("World item " + std::to_string(packet.worldItemId) +
                  " spawned");
  } else if (type == PacketType::ItemPickedUp) {
    ItemPickedUpPacket packet = deserializeItemPickedUp(e.data, e.size);

    // Get item info before erasing
    auto it = worldItems.find(packet.worldItemId);
    if (it != worldItems.end()) {
      uint32_t itemId = it->second.itemId;
      worldItems.erase(it);

      // If local player picked it up, show notification
      if (packet.playerId == localPlayerId) {
        ItemPickedUpEvent event;
        event.itemId = itemId;
        event.quantity = 1;
        EventBus::instance().publish(event);
      }
    }

    Logger::debug("World item " + std::to_string(packet.worldItemId) +
                  " picked up by player " + std::to_string(packet.playerId));
  }
}

void ClientPrediction::reconcile(const StateUpdatePacket& stateUpdate) {
  // Find our player in the state update
  const PlayerState* serverState = nullptr;
  for (const auto& player : stateUpdate.players) {
    if (player.playerId == localPlayerId) {
      serverState = &player;
      break;
    }
  }

  if (!serverState) {
    return;  // We're not in the game yet
  }

  // Update server tick
  localPlayer.lastServerTick = stateUpdate.serverTick;

  // Rewind to server state
  localPlayer.x = serverState->x;
  localPlayer.y = serverState->y;
  localPlayer.vx = serverState->vx;
  localPlayer.vy = serverState->vy;
  localPlayer.health = serverState->health;
  localPlayer.r = serverState->r;
  localPlayer.g = serverState->g;
  localPlayer.b = serverState->b;

  // Combat state mirrored from the server
  localPlayer.maxHealth = serverState->maxHealth;
  localPlayer.shield = serverState->shield;
  localPlayer.stateFlags = serverState->flags;
  localPlayer.speedMult = serverState->speedMult;
  localPlayer.resource = serverState->resource;
  localPlayer.kitMode = serverState->kitMode;
  localPlayer.kitMeter = serverState->kitMeter;
  localPlayer.chargeSlot =
      serverState->chargeSlot == 255 ? -1 : serverState->chargeSlot;
  localPlayer.chargeMs = serverState->charge;  // 0-255 progress on the client
  for (int slot = 0; slot < Arena::SLOT_COUNT; slot++) {
    localPlayer.cooldownMs[slot] = serverState->cooldowns[slot] * 10.0f;
  }
  localPlayer.characterId = serverState->characterId;
  PadState::aimReach = PadAim::reach(localPlayer.characterId);
  const Arena::KitInfo* kit = Arena::kitInfo(localPlayer.characterId);
  localPlayer.moveSpeed = kit ? kit->moveSpeed : Config::Player::SPEED;

  // While the server is moving us (dash, blink, round teleport) there is
  // nothing to predict: follow it exactly.
  if ((serverState->flags & PlayerFlags::MoveLocked) != 0 ||
      localPlayer.isDead()) {
    inputHistory.clear();
    return;
  }

  // Re-apply inputs the server has not processed yet
  MovementModifiers modifiers = modifiersFor(localPlayer);
  for (const auto& inputEvent : inputHistory) {
    if (inputEvent.inputSequence <= serverState->lastInputSequence) continue;
    MovementInput input(inputEvent.moveLeft, inputEvent.moveRight,
                        inputEvent.moveUp, inputEvent.moveDown, 16.67f,
                        worldWidth, worldHeight, collisionSystem);
    leashFor(arena, input);
    input.setAnalog(inputEvent.moveX, inputEvent.moveY);
    applyInput(localPlayer, input, modifiers);
  }

  // Remove old inputs from history (server has processed these)
  while (!inputHistory.empty() &&
         inputHistory.front().inputSequence <= serverState->lastInputSequence) {
    inputHistory.pop_front();
  }
}

void ClientPrediction::setupObjectiveEventHandlers() {
  // Subscribe to InteractInputEvent for objective interaction (F key)
  EventBus::instance().subscribe<InteractInputEvent>(
      [this](const InteractInputEvent&) {
        GameState currentState = GameStateManager::instance().getCurrentState();
        if (currentState != GameState::Playing) {
          return;
        }

        if (!localPlayer.isAlive()) {
          return;
        }

        // Send interaction request to server (server will check if player is
        // near objective) objectiveId = 0 means "nearest objective"
        ObjectiveInteractPacket packet;
        packet.objectiveId = 0;
        client->send(serialize(packet));
        Logger::debug("Sent objective interact request");
      });

  // Subscribe to NetworkPacketReceivedEvent for ObjectiveState packets
  EventBus::instance().subscribe<NetworkPacketReceivedEvent>(
      [this](const NetworkPacketReceivedEvent& e) {
        if (e.size == 0) return;

        PacketType type = static_cast<PacketType>(e.data[0]);

        if (type == PacketType::ShipLocation) {
          ShipLocationPacket packet = deserializeShipLocation(e.data, e.size);
          // The ship landed somewhere new (a new match): the last site's
          // objectives are gone; the server sends the new site's next.
          if (hasShip && (packet.x != shipX || packet.y != shipY)) {
            objectives.clear();
          }
          shipX = packet.x;
          shipY = packet.y;
          hasShip = true;
          Logger::debug("Received ship location at (" +
                        std::to_string(static_cast<int>(shipX)) + ", " +
                        std::to_string(static_cast<int>(shipY)) + ")");
          return;
        }

        if (type == PacketType::ObjectiveState) {
          ObjectiveStatePacket packet =
              deserializeObjectiveState(e.data, e.size);

          // Store objective in ClientPrediction for world-space rendering
          updateObjective(packet);

          // Publish ObjectiveUpdatedEvent for UISystem to display
          ObjectiveUpdatedEvent event;
          event.objectiveId = packet.objectiveId;
          event.state = packet.objectiveState;
          event.progress = packet.progress;

          // Generate name from objective type
          if (packet.objectiveType == 0) {  // AlienScrapyard
            if (packet.objectiveState ==
                static_cast<uint8_t>(ObjectiveState::ReadyToDeposit)) {
              event.name = "Alien Scrapyard (Return to deposit)";
            } else {
              event.name = "Alien Scrapyard";
            }
          } else if (packet.objectiveType == 1) {  // CaptureOutpost
            event.name = "Capture Outpost";
          } else if (packet.objectiveType == 2) {  // SalvageMedpacks
            event.name = "Salvage Medpacks";
          } else if (packet.objectiveType == 3) {  // RecoverProbe
            event.name = "Recover Probe";
          } else if (packet.objectiveType == 4) {  // SaveTheFrogs
            event.name = "Save the Frogs";
          } else if (packet.objectiveType == 5) {  // NoxiousGas
            event.name = "Noxious Gas";
          } else if (packet.objectiveType == 6) {  // LittleJohn
            event.name = "Little John";
          } else if (packet.objectiveType == 7) {  // DigPitTrap
            event.name = "Dig Pit Trap";
          } else if (packet.objectiveType == 8) {  // StringTripwire
            event.name = "String Tripwire";
          } else if (packet.objectiveType == 9) {  // DerelictTurret
            event.name = "Derelict Turret";
          } else {
            event.name = "Unknown Objective";
          }

          Logger::debug("Objective: " + event.name + " at (" +
                        std::to_string(static_cast<int>(packet.x)) + ", " +
                        std::to_string(static_cast<int>(packet.y)) + ")");

          EventBus::instance().publish(event);

          Logger::debug("Received objective state: " + event.name +
                        " state=" + std::to_string(packet.objectiveState) +
                        " progress=" + std::to_string(packet.progress));
        }
      });
}

void ClientPrediction::updateObjective(const ObjectiveStatePacket& packet) {
  ClientObjective& obj = objectives[packet.objectiveId];
  obj.id = packet.objectiveId;
  obj.type = static_cast<ObjectiveType>(packet.objectiveType);
  obj.state = static_cast<ObjectiveState>(packet.objectiveState);
  obj.x = packet.x;
  obj.y = packet.y;
  obj.radius = packet.radius;
  obj.progress = packet.progress;
  obj.enemiesRequired = packet.enemiesRequired;
  obj.enemiesKilled = packet.enemiesKilled;
  obj.depositX = packet.depositX;
  obj.depositY = packet.depositY;

  Logger::debug("Updated objective " + std::to_string(packet.objectiveId) +
                " at (" + std::to_string(packet.x) + ", " +
                std::to_string(packet.y) +
                ") radius=" + std::to_string(packet.radius));
}

void ClientPrediction::noteFrameHover(uint32_t playerId) {
  frameHover = playerId;
  frameHoverAt = std::chrono::duration<double>(
                     std::chrono::steady_clock::now().time_since_epoch())
                     .count();
}
