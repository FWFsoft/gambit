#pragma once

#include <deque>
#include <memory>
#include <unordered_map>
#include <vector>

#include "ClickOrders.h"
#include "EventBus.h"
#include "NetworkProtocol.h"
#include "Objective.h"
#include "Player.h"
#include "WalkBlocker.h"
#include "WorldConfig.h"
#include "WorldItem.h"

// Client-side objective data for rendering
struct ClientObjective {
  uint32_t id;
  ObjectiveType type;
  ObjectiveState state;
  float x, y;
  float radius;
  float progress;
  int enemiesRequired;
  int enemiesKilled;
  float depositX, depositY;
};

class ArenaClient;
class NetworkClient;
class CollisionSystem;
struct Camera;

class ClientPrediction {
 public:
  ClientPrediction(NetworkClient* client, uint32_t localPlayerId,
                   const WorldConfig& world);

  const Player& getLocalPlayer() const { return localPlayer; }
  // The map's solid shapes and terrain (null without a map).
  const CollisionSystem* getCollisionSystem() const { return collisionSystem; }
  Player& getLocalPlayerMutable() { return localPlayer; }

  const std::unordered_map<uint32_t, WorldItem>& getWorldItems() const {
    return worldItems;
  }

  // Get all objectives for rendering
  const std::unordered_map<uint32_t, ClientObjective>& getObjectives() const {
    return objectives;
  }

  bool hasShipLocation() const { return hasShip; }
  float getShipX() const { return shipX; }
  float getShipY() const { return shipY; }

  // Update an objective from network packet
  void updateObjective(const ObjectiveStatePacket& packet);

  // Set up objective event handlers (InteractInputEvent + ObjectiveState
  // packets)
  void setupObjectiveEventHandlers();

  // Reset character selection state (for returning to character select)
  // Back to the main menu: tell the server we left the fight (character 0)
  // so the next pick is accepted, and send that pick again.
  void resetCharacterSelection();

  // The connection was lost and made again: forget what the old session
  // told this client (items, objectives, the ship, unacknowledged inputs,
  // the selection and the order in hand) so the new session's welcome fills
  // it fresh. The hero's own place comes back from the server.
  void resetForReconnect();

  uint32_t getLocalPlayerId() const { return localPlayerId; }
  // Cursor position in world space as last sent to the server.
  float getAimX() const { return aimX; }
  float getAimY() const { return aimY; }
  // The view the cursor is aimed through. Without one (tests, headless) the
  // view is assumed to be centred on the local player.
  void setCamera(const Camera* camera) { this->camera = camera; }
  void setArena(const ArenaClient* arena) { this->arena = arena; }
  // Send any packet to the server (HUD actions: ready, infusions, debug).
  void sendToServer(const std::vector<uint8_t>& data);

  // Classic controls: the order being carried out, and where the last
  // click landed (for the marker). The enemy named as the auto-attack
  // target in the last input (0 = none), in either scheme.
  const Orders::Order& currentOrder() const { return order; }
  uint32_t attackTargetId() const { return attackTarget; }
  // The ally under the cursor, as the last input named them
  // (ClientInputPacket::hoverAllyId).
  uint32_t hoverAllyId() const { return heldHoverAlly; }
  bool attackMoveArmed() const { return armed; }
  // Volgore's Chain Drag is waiting for its click (AimedCast.h).
  bool castArmed() const { return aiming; }
  bool modernControls() const { return modern; }
  struct ClickMarker {
    float x = 0.0f, y = 0.0f;
    bool attack = false;  // attack-move or attack (red), else move (green)
    uint32_t serial = 0;  // bumped on every click
  };
  const ClickMarker& lastClick() const { return click; }

  // The selected target (#89 D1): what the target plate shows. Classic: LMB
  // on an enemy or ally selects it, on the ground clears it; attacking an
  // enemy selects it. Modern: LMB selects what it attacks. Tab cycles the
  // enemies near the hero in both. Selection alone never attacks.
  struct Selection {
    uint32_t id = 0;       // enemy id or player id; 0 = none
    bool isEnemy = true;
  };
  const Selection& selected() const { return selection; }
  // Select an ally (the ally frames, #89 D2).
  void selectAlly(uint32_t playerId);
  void clearSelection() { selection = Selection{}; }
  // The enemy (or, if none, the ally) whose body the cursor is on: what a
  // click would pick. 0 if none. ArenaView highlights it.
  uint32_t hoveredFoe() const { return hoverFoe; }
  uint32_t hoveredAlly() const { return hoverAlly; }
  // The HUD reports a crewmate's frame under the cursor each frame it draws
  // one; for the next input it counts as hovering that crewmate (heals go
  // to them: ClientInputPacket::hoverAllyId).
  void noteFrameHover(uint32_t playerId);
  // The ground point under the cursor (where a click walks to).
  float getGroundX() const { return groundX; }
  float getGroundY() const { return groundY; }
  // Kade: where his own mirrors stand (for mirror chains).
  std::vector<Arena::KadeMode::ChainPoint> ownMirrorPoints() const;
  // Kade: the mirror zone under the cursor (a click there shoots off it).
  uint32_t hoveredMirror() const { return hoverMirror & ~MIRROR_TARGET; }
  // How far Tab looks for enemies, from the hero.
  static constexpr float TAB_REACH = 700.0f;

  // Height above the feet that the cursor is assumed to point at, so that
  // clicking on an enemy's body aims at the ground point it stands on.
  static constexpr float AIM_HEIGHT = 26.0f;

 private:
  NetworkClient* client;
  uint32_t localPlayerId;
  bool receivedLocalPlayerId = false;
  Player localPlayer;
  float worldWidth;
  float worldHeight;
  CollisionSystem* collisionSystem;

  std::deque<LocalInputEvent> inputHistory;
  uint32_t localInputSequence;

  // World items (items lying on the ground)
  std::unordered_map<uint32_t, WorldItem> worldItems;

  // Objectives received from server
  std::unordered_map<uint32_t, ClientObjective> objectives;

  // Ship (home base) position received from server
  float shipX = 0.0f;
  float shipY = 0.0f;
  bool hasShip = false;

  const ArenaClient* arena = nullptr;  // not owned; may be null
  const Camera* camera = nullptr;  // not owned; may be null
  float aimX = 0.0f;
  float aimY = 0.0f;

  // The ground point under the cursor (aim without AIM_HEIGHT).
  float groundX = 0.0f;
  float groundY = 0.0f;
  Orders::Order order;
  uint32_t attackTarget = 0;  // the auto-attack target last sent
  bool armed = false;
  bool aiming = false;  // an aimed cast, showing its shape
  bool modern = false;
  ClickMarker click;
  Selection selection;
  uint32_t hoverFoe = 0;
  uint32_t hoverAlly = 0;
  uint32_t heldHoverAlly = 0;
  uint32_t frameHover = 0;   // noteFrameHover, valid briefly after
  double frameHoverAt = -1.0;
  // Kade's mirror under the cursor (zone id | MIRROR_TARGET), or 0.
  uint32_t hoverMirror = 0;
  // Marks a zone id among enemy ids in the orders' target list.
  static constexpr uint32_t ALLY_TARGET = 0x20000000u;
  static constexpr uint32_t MIRROR_TARGET = 0x80000000u;
  // An attack-move cast to send with this input (Arena::attackMoveCasts):
  // the LMB button, aimed at the clicked point.
  bool castPrimary = false;
  bool castHolding = false;  // ...and LMB is still down since
  bool padPrimaryHeld = false;  // the controller's attack trigger, last input
  float castAimX = 0.0f, castAimY = 0.0f;
  // Collision for path finding, built on first use (needs the map).
  std::unique_ptr<WalkBlocker> walkBlocker;
  // Paths keep this much room around the hero beyond its body.
  static constexpr float PATH_CLEARANCE = 4.0f;
  // The ally whose body is under (x, y), not the local player. 0 if none.
  uint32_t allyAt(float x, float y) const;
  // Enemies the orders can see (alive, in view), from the ArenaClient.
  std::vector<Orders::Foe> visibleFoes() const;
  // Turn this frame's click (classic) or LMB (modern) into an order or a
  // target, and steer. Fills the movement and target of `packet`.
  void steer(const LocalInputEvent& e, ClientInputPacket& packet);

  // Character selection state
  bool sentCharacterSelection;

  void onLocalInput(const LocalInputEvent& e);
  void onNetworkPacketReceived(const NetworkPacketReceivedEvent& e);

  void reconcile(const StateUpdatePacket& stateUpdate);
};
