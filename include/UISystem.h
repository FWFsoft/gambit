#pragma once

#include <SDL_mixer.h>

#include <deque>
#include <optional>
#include <string>

#include "Camera.h"
#include "EnemyInterpolation.h"
#include "EventBus.h"
#include "GameState.h"
#include "HeroesPage.h"
#include "LobbyScreen.h"
#include "RemotePlayerInterpolation.h"
#include "Settings.h"
#ifndef __EMSCRIPTEN__
#include "DirectJoin.h"
#endif

class Window;
class ClientPrediction;
class NetworkClient;
class ClientReconnect;
class Texture;
class DamageNumberSystem;
class EffectTracker;
class ArenaView;
class PresentationLayer;
struct ItemDefinition;

// UISystem manages ImGui frame lifecycle and rendering
// Subscribes to RenderEvent to draw UI after game world
class UISystem {
 public:
  static constexpr size_t HOST_BUF = 260;

  // Start on the lobby with a line on it (a Direct client whose host went
  // away between answering and joining).
  void openLobby(const std::string& note);

  UISystem(Window* window, ClientPrediction* clientPrediction,
           NetworkClient* client, DamageNumberSystem* damageNumbers,
           EffectTracker* effectTracker,
           RemotePlayerInterpolation* remoteInterpolation,
           EnemyInterpolation* enemyInterpolation, Camera* camera);
  ~UISystem();

  // Called each frame to render UI
  void render();

  // When set, the arena view draws the world and in-game HUD while playing
  // (replacing the old placeholder HUD).
  // Also hands the view the saved nameplates setting.
  void setArenaView(ArenaView* view);
  // The lost-connection panel (a network client only).
  void setReconnect(ClientReconnect* r) { reconnect = r; }

  // Closes the top-most overlay this system draws in `state` (the settings
  // panel, then the arena's suit screen); false if none was open. Wired to
  // InputSystem::setOverlayCloser so Esc always closes what's on top.
  bool closeTopOverlay(GameState state);

  // The look's scene target is resolved to the screen inside the ImGui
  // pass. ArenaView queues that; UISystem does it when ArenaView did not
  // draw (menus over the world).
  void setPresentation(PresentationLayer* layer) { presentation = layer; }

 private:
  void onRender(const RenderEvent& e);

  // Menu rendering
  void renderTitleScreen();
  void renderRunRecap();
  void renderCharacterSelect();
  // The role page: after Confirm, one screen on the chosen hero's role,
  // then into the run (or Lock in, co-op) or back to hero select.
  void renderRoleBrief(bool coop, const MatchStatePacket* match);
  void renderMainMenu();
  // The tiles (include/HomeScreen.h); renderMainMenu draws them unless the
  // player is away from a running match.
  void renderHomeScreen();
  void renderHeroesPage();
  void renderLobby(float displayW, float displayH, float scale);
  void renderSettingsPanel();
  // Tell the music and sound systems the current audio settings.
  void publishAudio();

  // Game UI rendering
  void renderHUD();
  void renderPauseMenu();
  void renderReconnectOverlay();
  void reconnectToMenu();
  void renderInventory();
  void renderArenaInventory();
  void renderDeathScreen();

  // UI interaction handlers
  void handleInventorySlotClick(int slotIndex, const ItemDefinition& item);
  void handleEquipmentSlotClick(int equipmentSlotIndex);
  void handleConsumableUse(int slotIndex, const ItemDefinition& item);

  // Notification system
  struct Notification {
    std::string message;
    float timestamp;  // Time when notification was created
  };
  void onItemPickedUp(const ItemPickedUpEvent& e);
  void renderNotifications();

  // Objective notification system
  struct ObjectiveNotification {
    uint32_t objectiveId;
    std::string name;
    uint8_t state;    // ObjectiveState enum value
    float progress;   // 0.0 - 1.0
    float timestamp;  // Time when notification was created/updated
  };
  void onObjectiveUpdated(const ObjectiveUpdatedEvent& e);
  void renderObjectiveActivity();

  // Effect display
  void renderEffectBars();

  // Minimap
  void renderMinimap();

  // State
  Window* window;
  ClientPrediction* clientPrediction;
  NetworkClient* client;
  DamageNumberSystem* damageNumberSystem;
  EffectTracker* effectTracker;
  RemotePlayerInterpolation* remoteInterpolation;
  EnemyInterpolation* enemyInterpolation;
  Camera* camera;
  ArenaView* arenaView = nullptr;
  bool reconnectShown = false;
  ClientReconnect* reconnect = nullptr;  // not owned; null when embedded
  PresentationLayer* presentation = nullptr;  // not owned; may be null
  // State shown on the last rendered frame. A key press that changes state
  // (title -> character select) must not also act on the new screen.
  GameState lastRenderedState = GameState::TitleScreen;
  Settings settings;  // applied and saved as they change
  bool showSettings;
  float recapShownAt = 0.0f;   // when the run recap came up
  bool showHeroes = false;  // the Heroes page, from the Heroes tile
  HeroesPage::State heroesPage;
  float titleFocusedS = 0.0f;  // how long the window has had focus (title)
  bool soloFailed = false;  // Solo with AI could not start a client
  // The lobby Play opens (home screen panel): four player boxes and modes.
  bool showLobby = false;
  // Set when the lobby sends you to hero select, so Esc there lands back
  // in the lobby on the mode you chose.
  bool lobbyReturn = false;
  std::optional<LobbyScreen::Mode> lobbyFocus;  // mode to hand focus to
  std::string lobbyNote;  // why a mode did not start (shown when set)
  bool lobbyNoteShown = false;
#ifndef __EMSCRIPTEN__
  DirectJoin directJoin;       // the attempt on the saved host
#endif
  std::string directAddress;   // what Direct is reaching, for the lines
#ifndef __EMSCRIPTEN__
  // Direct's password panel, for a host that has one. The typed text lives
  // in passwordBuf and is wiped once it is handed on; directPassword is the
  // copy an attempt is checking, until the new client starts.
  static constexpr size_t PASSWORD_BUF = 129;  // PasswordAuth::MAX_PASSWORD + 1
  bool passwordPrompt = false;
  bool passwordOpen = false;      // OpenPopup is due
  int passwordNote = 0;           // 0 none, 1 wrong, 2 too many tries
  char passwordBuf[PASSWORD_BUF] = {0};
  std::string directPassword;
  void drawPasswordPanel(float scale);
  void closePasswordPrompt();
#endif
  // The Settings host field's text while it is being edited.
  char hostBuf[HOST_BUF] = {0};
  bool hostBufLoaded = false;
  bool hostBad = false;
  LobbyScreen::Mode lobbyFocused = LobbyScreen::Mode::Training;
  // Which panel was open last frame, to hand focus back to its tile.
  bool homeHadHeroes = false, homeHadSettings = false, homeHadLobby = false;
  // The character you left a running match with for the main menu (0: not
  // away). Rejoin picks it again; Abandon gives the place up (issue #52).
  uint32_t awayCharacterId = 0;
  // The hero whose role page is up (0: none).
  uint32_t roleBriefFor = 0;
  std::deque<Notification> notifications;  // Active pickup notifications
  std::deque<ObjectiveNotification>
      objectiveNotifications;  // Active objective notifications
  float currentTime;           // Accumulated time in seconds

  // Title screen assets
  Texture* titleScreenBackground;
  float titleShownAt;  // currentTime when the title last appeared
  // The dungeon exit's ending lands on the title with the picture already
  // up: no fade from black, and the prompt fades in from this time. -1 for
  // an ordinary title.
  float titlePromptFrom = -1.0f;

  // Character selection state
  uint32_t hoveredCharacterId;   // Character mouse is over (0 = none)
  uint32_t selectedCharacterId;  // Character selected for preview (0 = none)
  float selectionAnimationTime;  // For pulsing/growing effect
  int keyboardFocusedIndex;      // Character focused by keyboard (-1 = none)
  // Co-op hero select: the hover and pick last sent (LobbyCursorPacket), so
  // a packet goes only when they change. 255: nothing sent yet.
  uint8_t sentHover = 255;
  uint8_t sentPick = 255;
  // Whether this screen is a co-op lobby (two or more people choosing).
  bool coopSelect = false;

  // Keyboard navigation event handlers
  void onKeyDown(const KeyDownEvent& e);

  // Debug coordinate display
  bool showCoordinates;
};
