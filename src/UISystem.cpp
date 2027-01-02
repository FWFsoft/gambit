#include "UISystem.h"

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl2.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "AdminMode.h"
#include "ArenaClient.h"
#include "ArenaData.h"
#include "ArenaView.h"
#include "CampStyle.h"
#include "CharacterRegistry.h"
#include "CharacterSelectionState.h"
#include "ClientPrediction.h"
#include "ClientReconnect.h"
#include "DamageNumberSystem.h"
#include "Effect.h"
#include "EffectTracker.h"
#include "GameStateManager.h"
#include "HeroArt.h"
#include "HeroTutorial.h"
#include "HeroTutorialClient.h"
#include "HomeScreen.h"
#include "HostAddress.h"
#include "ImpactFrame.h"
#include "IntroShot.h"
#include "ItemRegistry.h"
#include "Letterbox.h"
#include "LiveHero.h"
#include "LobbyScreen.h"
#include "LobbyStart.h"
#include "Logger.h"
#include "MapSelectionState.h"
#include "MatchDirector.h"
#include "MilesTerminalUi.h"
#include "NetworkClient.h"
#include "PadState.h"
#include "Player.h"
#include "PlayerProfile.h"
#include "RunEndingClient.h"
#include "RunRecapScreen.h"
#include "RunRecapStore.h"
#include "SlotKeys.h"
#include "Text.h"
#include "Texture.h"
#include "TextureManager.h"
#include "TitleScreen.h"
#include "Window.h"
#include "config/GameplayConfig.h"
#include "config/PlayerConfig.h"
#include "config/ScreenConfig.h"
#ifndef __EMSCRIPTEN__
#include "SoloLaunch.h"
#ifndef __EMSCRIPTEN__
#include "transport/PasswordAuth.h"
#endif
#endif

UISystem::UISystem(Window* window, ClientPrediction* clientPrediction,
                   NetworkClient* client, DamageNumberSystem* damageNumbers,
                   EffectTracker* effectTracker,
                   RemotePlayerInterpolation* remoteInterpolation,
                   EnemyInterpolation* enemyInterpolation, Camera* camera)
    : window(window),
      clientPrediction(clientPrediction),
      client(client),
      damageNumberSystem(damageNumbers),
      effectTracker(effectTracker),
      remoteInterpolation(remoteInterpolation),
      enemyInterpolation(enemyInterpolation),
      camera(camera),
      showSettings(false),
      currentTime(0.0f),
      titleShownAt(0.0f),
      hoveredCharacterId(0),
      selectedCharacterId(0),
      selectionAnimationTime(0.0f),
      keyboardFocusedIndex(-1),
      showCoordinates(false) {
  // Load settings; the music and sound systems (made before us) apply them.
  settings.load(Settings::path());
  if (settings.admin) AdminMode::enable();
  publishAudio();
  EventBus::instance().publish(
      ControlSchemeChangedEvent{settings.modernControls});
  MilesTerminalUi::setRightClickCancels(settings.terminalRightClickCancels);
  // Z (ArenaView): nameplates on or off, saved.
  EventBus::instance().subscribe<NameplatesToggledEvent>(
      [this](const NameplatesToggledEvent& e) {
        settings.nameplates = e.on;
        settings.save(Settings::path());
      });
  // Full screen changed (the switch below, or Alt+Enter in the window): save
  // it so the next start opens the same way.
  EventBus::instance().subscribe<FullscreenChangedEvent>(
      [this](const FullscreenChangedEvent& e) {
        settings.fullscreen = e.on;
        settings.save(Settings::path());
      });
  // M / F2 (InputSystem): the same mute as the Settings checkbox, saved.
  EventBus::instance().subscribe<ToggleMuteEvent>(
      [this](const ToggleMuteEvent&) {
        settings.muted = !settings.muted;
        publishAudio();
        settings.save(Settings::path());
      });

  // Subscribe to keyboard events for navigation
  EventBus::instance().subscribe<KeyDownEvent>(
      [this](const KeyDownEvent& e) { onKeyDown(e); });

  // The title's music (First Contact, looping) belongs to MusicSystem,
  // which follows the game state and the player's volume and mute.
  // The prompt's pulse starts from its dimmest each time the title shows.
  EventBus::instance().subscribe<GameStateChangedEvent>(
      [this](const GameStateChangedEvent& e) {
        if (e.newState == GameState::RunRecap) recapShownAt = currentTime;
        // The hero you play sits at the camp's fire next time.
        const auto& picked = CharacterSelectionState::instance();
        // The tutorial is Wade's: a run as someone else does not finish it.
        if (e.newState == GameState::Playing && picked.hasSelection() &&
            picked.getSelectedCharacterId() != Arena::CharacterId::Wade) {
          Title::finishTutorial();
        }
        if (e.newState == GameState::Playing && picked.hasSelection() &&
            settings.lastHero !=
                static_cast<int>(picked.getSelectedCharacterId())) {
          settings.lastHero = static_cast<int>(picked.getSelectedCharacterId());
          settings.save(Settings::path());
        }
        if (e.newState == GameState::TitleScreen) {
          titleShownAt = currentTime;
          titlePromptFrom = -1.0f;
          if (RunEnding::takeTitleFromEnding()) {
            // The opening tutorial played to its end: launches open on the
            // home screen from now on.
            if (Title::finishTutorial()) {
              PlayerProfile::store().markTutorialCompleted(
                  static_cast<int64_t>(std::time(nullptr)));
              Logger::info("Tutorial: finished");
            }
            titleShownAt = currentTime - Title::FADE_IN_S;
            titlePromptFrom = currentTime;
          }
        }
        // The press that leaves the ending's title: out of the run, home.
        if (e.previousState == GameState::TitleScreen &&
            e.newState != GameState::TitleScreen && this->clientPrediction) {
          RunEnding::onTitlePressed(*this->clientPrediction);
          awayCharacterId = 0;
        }
      });

  EventBus::instance().subscribe<RenderEvent>(
      [this](const RenderEvent& e) { onRender(e); });

  EventBus::instance().subscribe<ItemPickedUpEvent>(
      [this](const ItemPickedUpEvent& e) { onItemPickedUp(e); });

  EventBus::instance().subscribe<ObjectiveUpdatedEvent>(
      [this](const ObjectiveUpdatedEvent& e) { onObjectiveUpdated(e); });

  EventBus::instance().subscribe<UpdateEvent>([this](const UpdateEvent& e) {
    currentTime += e.deltaTime / 1000.0f;  // Convert ms to seconds

    // Remove old notifications (after 3 seconds)
    while (!notifications.empty() &&
           currentTime - notifications.front().timestamp > 3.0f) {
      notifications.pop_front();
    }

    // Remove old objective notifications (after 5 seconds)
    while (!objectiveNotifications.empty() &&
           currentTime - objectiveNotifications.front().timestamp > 5.0f) {
      objectiveNotifications.pop_front();
    }
  });

  Logger::info("UISystem initialized");
}

UISystem::~UISystem() {}

void UISystem::onRender(const RenderEvent& e) { render(); }

void UISystem::render() {
  // The lost-connection panel is up over the match world (set last frame).
  const bool reconnectUp = reconnectShown;
  // A controller navigates ImGui panels (pause, suit infusions, end screen)
  // with the D-pad / A / B, but only while one is up: during play the same
  // buttons belong to the hero. Title and character select are driven as
  // key presses instead (InputSystem).
  {
    const GameState state = GameStateManager::instance().getCurrentState();
    const bool menuUp =
        state == GameState::Paused || state == GameState::Inventory ||
        state == GameState::MainMenu ||
        (state == GameState::Playing && PadState::overlayOpen && !reconnectUp);
    ImGuiIO& io = ImGui::GetIO();
    // Arrow keys, Tab and Enter walk the home screen's tiles; in play they
    // belong to the game.
    if (state == GameState::MainMenu) {
      io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    } else {
      io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
    }
    const bool navOn =
        (io.ConfigFlags & ImGuiConfigFlags_NavEnableGamepad) != 0;
    if (!PadState::bound || !menuUp) {
      io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
    } else if (!navOn && !PadState::holding) {
      // Wait for the controller to be let go first: ImGui hears nothing
      // from it while navigation is off, so a button still held from the
      // fight would read as a fresh press on the menu.
      io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    }
  }

  // Start ImGui frame
  ImGui_ImplOpenGL3_NewFrame();
  ImGui_ImplSDL2_NewFrame();
  // The UI is laid out at the game's fixed size. A window of another size
  // (couch co-op tiles) gets the same picture scaled to its pixels.
  if (SDL_Window* sdlWindow = SDL_GL_GetCurrentWindow()) {
    int drawW = 0, drawH = 0;
    SDL_GL_GetDrawableSize(sdlWindow, &drawW, &drawH);
    if (drawW > 0 && drawH > 0) {
      // The picture's rectangle, not the whole window: a window of another
      // shape has bars around it (Letterbox.h).
      const Letterbox::Rect box = Letterbox::rectFor(drawW, drawH);
      ImGuiIO& frameIo = ImGui::GetIO();
      frameIo.DisplaySize = ImVec2(static_cast<float>(Config::Screen::WIDTH),
                                   static_cast<float>(Config::Screen::HEIGHT));
      frameIo.DisplayFramebufferScale =
          ImVec2(box.w / static_cast<float>(Config::Screen::WIDTH),
                 box.h / static_cast<float>(Config::Screen::HEIGHT));
    }
  }
  ImGui::NewFrame();

  // Render UI based on game state
  GameState currentState = GameStateManager::instance().getCurrentState();

  // The settings panel belongs to the title screen, main menu and pause
  // menu; leaving them (Esc resumes the game) closes it. Changes are
  // already applied and saved, so nothing is lost.
  if (currentState != GameState::TitleScreen &&
      currentState != GameState::MainMenu &&
      currentState != GameState::Paused) {
    showSettings = false;
  }

  if (!showSettings) hostBufLoaded = false;  // read the saved host next time

  switch (currentState) {
    case GameState::TitleScreen:
      renderTitleScreen();
      break;
    case GameState::CharacterSelect:
      renderCharacterSelect();
      break;
    case GameState::MainMenu:
      renderMainMenu();
      if (showSettings) {
        renderSettingsPanel();
      }
      break;
    case GameState::Playing:
      if (arenaView) {
        arenaView->render();
        break;
      }
      renderHUD();
      // Show death screen overlay if player is dead
      if (clientPrediction && clientPrediction->getLocalPlayer().isDead()) {
        renderDeathScreen();
      }
      break;
    case GameState::Paused:
      if (arenaView) {
        arenaView->render();
      } else {
        renderHUD();
      }
      renderPauseMenu();
      if (showSettings) {
        renderSettingsPanel();
      }
      break;
    case GameState::Inventory:
      if (arenaView) {
        renderArenaInventory();
      } else {
        renderInventory();
      }
      break;
    case GameState::RunRecap:
      renderRunRecap();
      break;
  }

  // The arena view has its own prompts, effect chips and damage numbers.
  if (!arenaView) {
    // Render pickup notifications (always on top, except in main menu)
    if (currentState != GameState::MainMenu) {
      renderNotifications();
      renderObjectiveActivity();
    }

    // Render effect bars (only during gameplay)
    if (currentState == GameState::Playing) {
      renderEffectBars();
    }

    // Render damage numbers (only during gameplay)
    if (currentState == GameState::Playing && damageNumberSystem) {
      damageNumberSystem->render();
    }
  }

  // A lost connection: say so over whatever the match was showing, and
  // keep the hero's buttons for the panel (its choices are keys and pad).
  reconnectShown = reconnect &&
                   reconnect->phase() != ClientReconnect::Phase::Online &&
                   showsMatchWorld(currentState);
  PadState::reconnectPanel =
      !reconnectShown
          ? 0
          : (reconnect->phase() == ClientReconnect::Phase::GaveUp ? 2 : 1);
  if (reconnectShown) {
    renderReconnectOverlay();
    PadState::overlayOpen = true;
  } else {
    PadState::reconnectChoice = 0;
  }

  lastRenderedState = currentState;

  // A scene RenderSystem opened must reach the screen this frame, under
  // every window, even when the arena view did not draw.
  if (presentation && presentation->sceneOpen() &&
      !presentation->resolveQueued()) {
    ImDrawList* background = ImGui::GetBackgroundDrawList();
    background->AddCallback(
        [](const ImDrawList*, const ImDrawCmd* cmd) {
          static_cast<PresentationLayer*>(cmd->UserCallbackData)->resolve();
        },
        presentation);
    background->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
    presentation->markResolveQueued();
  }

  // The look techniques panel (F3): every technique of the hero look
  // lab as a switch, to check each one in game.
  LiveHeroes::techniquesPanel();

  // Render ImGui
  ImGui::Render();
  ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

// The run recap after an ending: the server's numbers, kept by this client
// (RunRecapStore.h). No buttons: Settings and Quit are not on this screen, so
// nothing but a press goes on. A click anywhere is a press, by the same rule
// as on the title.
void UISystem::renderRunRecap() {
  const ImVec2 windowSize = ImGui::GetIO().DisplaySize;
  const auto& recap = RunRecap::store().packet;
  if (recap) {
    RunRecapScreen::draw(
        *recap, clientPrediction ? clientPrediction->getLocalPlayerId() : 0,
        std::max(0.0f, currentTime - recapShownAt), windowSize,
        ImGui::GetIO().DisplayFramebufferScale);
  }
  titleFocusedS = SDL_GetKeyboardFocus() != nullptr
                      ? titleFocusedS + ImGui::GetIO().DeltaTime
                      : 0.0f;
  if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
      !ImGui::GetIO().WantCaptureMouse && Title::clickCounts(titleFocusedS)) {
    EventBus::instance().publish(KeyDownEvent{SDLK_RETURN});
  }
}

void UISystem::renderTitleScreen() {
  if (Title::firstBoot() && arenaView) arenaView->preload();
  ImVec2 windowSize = ImGui::GetIO().DisplaySize;
  const float shown = std::max(0.0f, currentTime - titleShownAt);

  // The crash intro's opening shot, at rest: the same drawing the intro
  // starts with (ArenaIntro.cpp), so the two can join without a jump.
  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(windowSize);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::Begin("##TitleBackground", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                   ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground);
  ImDrawList* shot = ImGui::GetWindowDrawList();
  Arena::Intro::drawTitlePicture(shot, windowSize,
                                 ImGui::GetIO().DisplayFramebufferScale);
  // Up from black, a little faster than the intro's own fade.
  const float black = 1.0f - std::min(1.0f, shown / Title::FADE_IN_S);
  if (black > 0.0f) {
    shot->AddRectFilled(ImVec2(0, 0), windowSize,
                        IM_COL32(0, 0, 0, static_cast<int>(black * 255.0f)));
  }
  ImGui::End();
  ImGui::PopStyleVar(2);

  // "Press any button to continue", a slow swell about once a second.
  ImVec2 center = ImGui::GetMainViewport()->GetCenter();
  // In the lower letterbox bar: black behind it, whatever the planet does.
  float yPos = windowSize.y - Arena::Intro::LETTERBOX_H * 0.5f;
  ImGui::SetNextWindowPos(ImVec2(center.x, yPos), ImGuiCond_Always,
                          ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowBgAlpha(0.0f);

  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

  ImGui::Begin("##TitlePrompt", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs |
                   ImGuiWindowFlags_AlwaysAutoResize);

  float alpha = Title::promptAlpha(shown) * (1.0f - black);
  if (titlePromptFrom >= 0.0f) {
    alpha *= std::min(1.0f, (currentTime - titlePromptFrom) / 0.6f);
  }
  ImGui::SetWindowFontScale(1.35f);
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.95f, 1.0f, alpha));
  ImGui::TextUnformatted(Text::cstr(Text::Id::MenuPressAnyKey));
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();

  ImGui::End();

  // Settings and Quit buttons in bottom-right corner
  ImGui::SetNextWindowPos(ImVec2(windowSize.x - 20, windowSize.y - 20),
                          ImGuiCond_Always, ImVec2(1.0f, 1.0f));
  ImGui::SetNextWindowBgAlpha(0.5f);

  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

  ImGui::Begin("##TitleButtons", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize);

  if (ImGui::Button(Text::cstr(Text::Id::MenuSettings), ImVec2(100, 30))) {
    showSettings = true;
  }

#ifndef __EMSCRIPTEN__
  // A browser tab cannot close itself: Quit there would only stop the
  // main loop and leave a frozen frame. The page has its own controls.
  ImGui::SameLine();

  if (ImGui::Button(Text::cstr(Text::Id::MenuQuit), ImVec2(100, 30))) {
    Logger::info("Quit: the Quit button (title screen)");
    window->close();
  }
#endif

  ImGui::End();
  ImGui::PopStyleVar();

  titleFocusedS = SDL_GetKeyboardFocus() != nullptr
                      ? titleFocusedS + ImGui::GetIO().DeltaTime
                      : 0.0f;

  // Render settings panel if open
  if (showSettings) {
    renderSettingsPanel();
    return;
  }

  // A click anywhere but on the buttons is a press too. It goes the way a
  // pad button does, as Enter, so the same rules apply (Title::PressGate).
  // The click that gives the window focus arrives here as well (ImGui's SDL
  // backend turns that on), so the window must have had focus for a moment.
  if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
      !ImGui::GetIO().WantCaptureMouse && Title::clickCounts(titleFocusedS)) {
    EventBus::instance().publish(KeyDownEvent{SDLK_RETURN});
  }
}

namespace {
constexpr int CHARACTER_COLUMNS = 6;
struct CharacterRow {
  const char* label;
  std::vector<const CharacterDefinition*> characters;
};

const std::vector<CharacterRow>& characterRows() {
  static const auto rows = [] {
    std::vector<CharacterRow> result;
    const auto& roster = CharacterRegistry::instance().getAllCharacters();
    for (auto role : Arena::CREW_ROLES) {
      CharacterRow row{Arena::archetypeName(role), {}};
      for (const auto& character : roster) {
        const auto* kit = Arena::kitInfo(character.id);
        if (kit && Arena::crewRole(*kit) == role &&
            Arena::isOnRoster(character.id)) {
          row.characters.push_back(&character);
        }
      }
      // A hero whose kit is a stand-in is never the first of their role.
      std::stable_partition(row.characters.begin(), row.characters.end(),
                            [](const CharacterDefinition* c) {
                              return !Arena::kitInTheWorks(c->id);
                            });
      result.push_back(std::move(row));
    }
    CharacterRow locked{Text::cstr(Text::Id::CharSelInDevelopmentRow), {}};
    for (const auto& character : roster) {
      if (Arena::isOnRoster(character.id)) continue;
      if (locked.characters.size() == CHARACTER_COLUMNS) {
        result.push_back(std::move(locked));
        locked = {nullptr, {}};
      }
      locked.characters.push_back(&character);
    }
    if (!locked.characters.empty()) result.push_back(std::move(locked));
    return result;
  }();
  return rows;
}

// MILES types his kit, so a controller cannot play him
// (docs/design/miles-kit.md).
bool needsKeyboard(uint32_t characterId) {
  return characterId == Arena::CharacterId::Miles;
}
bool padLockedOut(uint32_t characterId) {
  return needsKeyboard(characterId) && PadState::active;
}

bool roleTaken(const ArenaClient* arena, uint32_t localId,
               Arena::Archetype role) {
  if (!arena || !arena->hasMatch()) return false;
  for (const auto& player : arena->match().players) {
    if (player.playerId == localId || isCpuPlayer(player.playerId)) continue;
    const auto* kit = Arena::kitInfo(player.characterId);
    if (kit && Arena::crewRole(*kit) == role) return true;
  }
  return false;
}
}  // namespace

void UISystem::renderCharacterSelect() {
  // Update animation time
  selectionAnimationTime = currentTime;
  // It opens on the hero at your seat by the fire.
  if (lastRenderedState != GameState::CharacterSelect &&
      selectedCharacterId == 0 && settings.lastHero != 0) {
    selectedCharacterId = yourHero();
  }

  ImVec2 windowSize = ImGui::GetIO().DisplaySize;
  ImVec2 center = ImGui::GetMainViewport()->GetCenter();

  // Title at top
  ImGui::SetNextWindowPos(ImVec2(center.x, 30), ImGuiCond_Always,
                          ImVec2(0.5f, 0.0f));
  ImGui::SetNextWindowBgAlpha(0.0f);

  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::Begin("##CharacterSelectTitle", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize |
                   ImGuiWindowFlags_NoBringToFrontOnFocus);

  ImGui::SetWindowFontScale(2.5f);
  ImGui::TextUnformatted(Text::cstr(Text::Id::CharSelTitle));
  ImGui::SetWindowFontScale(1.0f);

  ImGui::End();
  ImGui::PopStyleVar();

  // TOP-LEFT: Character grid
  const CharacterRegistry& registry = CharacterRegistry::instance();
  const auto& rows = characterRows();
  const auto* arena = arenaView ? arenaView->arenaClient() : nullptr;
  const uint32_t localId = clientPrediction->getLocalPlayerId();

  // A co-op lobby (two or more people): everyone chooses here and sees what
  // the others hover, hold and lock in, live (LobbyCursorPacket). Locking in
  // keeps you on this screen; the host starts the run from it and everyone
  // goes in together. Alone, Confirm goes straight to the ship as before.
  const MatchStatePacket* match =
      arena && arena->hasMatch() ? &arena->match() : nullptr;
  const bool inLobby = match && arena->phase() == Arena::MatchPhase::Lobby;
  std::vector<uint32_t> humans;  // P1 (the host), P2, ...
  if (match) {
    for (const auto& p : match->players) {
      if (!isCpuPlayer(p.playerId)) humans.push_back(p.playerId);
    }
  }
  // The host is P1; the rest in the order they joined (ids count up).
  std::sort(humans.begin(), humans.end(), [&](uint32_t a, uint32_t b) {
    const bool hostA = match->hostId == a, hostB = match->hostId == b;
    return hostA != hostB ? hostA : a < b;
  });
  // A hosted run (MatchDirector::fullCrewHumans): the lobby waits for the
  // crew even with one person in it, and only an admin client starts it
  // early. Otherwise the host starts it, as before.
  const bool hosted = inLobby && match->crewNeeded > 0;
  const LobbyStart::View startView =
      inLobby ? LobbyStart::view(match->crewNeeded, AdminMode::enabled(),
                                 static_cast<int>(humans.size()),
                                 match->hostId == localId)
              : LobbyStart::View{};
  const bool coop = inLobby && startView.coop;
  coopSelect = coop;
  const bool isHost = coop && startView.canStart;
  int humansLocked = 0;
  if (match) {
    for (const auto& p : match->players) {
      if (!isCpuPlayer(p.playerId) && p.characterId != 0) humansLocked++;
    }
  }
  const bool lockedIn = CharacterSelectionState::instance().hasSelection();
  if (lockedIn && match && !inLobby) {
    // The host started the run: in you go.
    GameStateManager::instance().transitionTo(GameState::Playing);
    return;
  }
  if (roleBriefFor != 0) {
    renderRoleBrief(coop, match);
    return;
  }
  auto lockedOf = [&](uint32_t id) -> uint32_t {
    if (!match) return 0;
    for (const auto& p : match->players) {
      if (p.playerId == id) return p.characterId;
    }
    return 0;
  };
  auto slotOf = [&](uint32_t id) -> int {
    for (size_t i = 0; i < humans.size(); i++) {
      if (humans[i] == id) return static_cast<int>(i);
    }
    return 0;
  };
  auto slotName = [&](uint32_t id) {
    return "P" + std::to_string(slotOf(id) + 1);
  };
  // One colour a player, by join order, on their tags and their crew card.
  static const ImU32 SLOT_COLOURS[4] = {
      IM_COL32(255, 196, 70, 255), IM_COL32(80, 200, 255, 255),
      IM_COL32(255, 110, 190, 255), IM_COL32(150, 230, 90, 255)};
  auto slotColour = [&](uint32_t id) { return SLOT_COLOURS[slotOf(id) % 4]; };
  auto nameOf = [&](uint32_t characterId) -> std::string {
    const CharacterDefinition* c =
        CharacterRegistry::instance().getCharacter(characterId);
    return c ? c->name : std::string();
  };
  const auto* selectedKit = Arena::kitInfo(selectedCharacterId);
  const float previewWidth = std::min(440.0f, windowSize.x * 0.38f);
  const float gridWidth = std::min(760.0f, windowSize.x - previewWidth - 85.0f);
  // The crew row sits under the grid in a co-op lobby.
  const float crewRowHeight = coop ? 62.0f : 0.0f;
  const float gridHeight = std::max(
      100.0f, windowSize.y - 185.0f - (coop ? crewRowHeight + 8.0f : 0.0f));
  const auto& style = ImGui::GetStyle();
  const float portraitSize = std::max(
      30.0f, std::min({112.0f,
                       (gridWidth - 2 * style.WindowPadding.x -
                        (CHARACTER_COLUMNS - 1) * style.ItemSpacing.x) /
                           CHARACTER_COLUMNS,
                       (gridHeight - 2 * style.WindowPadding.y -
                        5 * (ImGui::GetTextLineHeightWithSpacing() +
                             style.ItemSpacing.y) -
                        rows.size() * style.ItemSpacing.y) /
                           static_cast<float>(rows.size())}));

  ImGui::SetNextWindowPos(ImVec2(30, 96), ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(gridWidth, gridHeight), ImGuiCond_Always);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

  ImGui::Begin("Character Grid", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoBringToFrontOnFocus);

  hoveredCharacterId = 0;

  int index = 0;
  for (size_t rowIndex = 0; rowIndex < rows.size(); ++rowIndex) {
    const auto& row = rows[rowIndex];
    const bool hasRole = rowIndex < std::size(Arena::CREW_ROLES);
    const auto role =
        hasRole ? Arena::CREW_ROLES[rowIndex] : Arena::Archetype::Defender;
    const bool taken = hasRole && roleTaken(arena, localId, role);
    if (hasRole) {
      const char* occupant =
          Text::cstr(taken ? Text::Id::CharSelRoleTaken
                     : selectedKit && Arena::crewRole(*selectedKit) == role
                         ? Text::Id::CharSelRoleYourPick
                     : startView.mentionCpu ? Text::Id::CharSelRoleCpu
                                            : Text::Id::LobbyOpen);
      ImGui::TextUnformatted(Text::fmt(Text::Id::CharSelRoleRow,
                                       {{"role", row.label}, {"who", occupant}})
                                 .c_str());
    } else if (row.label) {
      ImGui::TextUnformatted(row.label);
    }
    for (size_t col = 0; col < row.characters.size(); ++col, ++index) {
      const CharacterDefinition& character = *row.characters[col];
      const bool playable = hasRole && !taken && !padLockedOut(character.id);

      if (col > 0) {
        ImGui::SameLine();
      }

      ImGui::PushID(character.id);

      bool isSelected = (selectedCharacterId == character.id);
      bool isFocused = (keyboardFocusedIndex == index);

      // Calculate display size with selection animation (doesn't affect layout)
      float displaySize = portraitSize;
      if (isSelected) {
        // Grow by 10% with subtle pulse
        float pulse = 1.0f + 0.05f * sinf(selectionAnimationTime * 4.0f);
        displaySize = portraitSize * 1.1f * pulse;
      }

      // The new icon where there is one, else the portrait card. The size is
      // the most it grows to, so choosing a hero does not make one per frame.
      ImTextureID portrait = HeroArt::icon(
          character.name, isSelected ? portraitSize * 1.155f : portraitSize);
      if (!portrait) {
        const Texture* card = TextureManager::instance().get(
            character.getCharacterPortraitPath());
        if (card && card->isLoaded()) {
          portrait = (ImTextureID)(intptr_t)card->getID();
        }
      }

      // If portrait exists, use it as image button
      if (portrait) {
        // Create invisible button for click detection (fixed size for layout)
        ImVec2 cursorPos = ImGui::GetCursorScreenPos();
        bool clicked = ImGui::InvisibleButton(
            "##portrait", ImVec2(portraitSize, portraitSize));

        // Calculate centered position for scaled portrait
        float offset = (displaySize - portraitSize) / 2.0f;
        ImVec2 topLeft =
            HeroArt::snap(ImVec2(cursorPos.x - offset, cursorPos.y - offset));
        ImVec2 bottomRight =
            ImVec2(topLeft.x + displaySize, topLeft.y + displaySize);

        // Draw texture centered and scaled (doesn't affect layout)
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        drawList->AddImage(portrait, topLeft, bottomRight);

        // Characters without a kit yet are concept-only: dim them.
        if (!playable) {
          drawList->AddRectFilled(topLeft, bottomRight,
                                  IM_COL32(8, 8, 14, 175));
          drawList->AddText(ImVec2(topLeft.x + 6.0f, bottomRight.y - 18.0f),
                            IM_COL32(200, 200, 215, 255),
                            character.name.c_str());
        } else {
          drawList->AddRect(topLeft, bottomRight, IM_COL32(120, 255, 170, 200),
                            0.0f, 0, 2.0f);
          drawList->AddRectFilled(ImVec2(topLeft.x, bottomRight.y - 18.0f),
                                  bottomRight, IM_COL32(0, 0, 0, 170));
          drawList->AddText(ImVec2(topLeft.x + 6.0f, bottomRight.y - 16.0f),
                            IM_COL32(150, 255, 190, 255),
                            character.name.c_str());
        }
        if (hasRole && needsKeyboard(character.id)) {
          drawList->AddRectFilled(topLeft,
                                  ImVec2(bottomRight.x, topLeft.y + 18.0f),
                                  IM_COL32(0, 0, 0, 170));
          drawList->AddText(
              ImVec2(topLeft.x + 3.0f, topLeft.y + 2.0f),
              IM_COL32(255, 206, 92, 255),
              Text::cstr(displaySize < 100.0f ? Text::Id::CharSelKeyboardShort
                                              : Text::Id::CharSelKeyboardOnly));
        }
        if (isSelected) {
          drawList->AddRect(topLeft, bottomRight, IM_COL32(255, 255, 255, 255),
                            0.0f, 0, 3.0f);
        }

        // Draw keyboard focus border (yellow)
        if (isFocused) {
          drawList->AddRect(topLeft, bottomRight, IM_COL32(255, 255, 0, 255),
                            0.0f, 0, 3.0f);
        }

        if (clicked && playable && !(coop && lockedIn)) {
          selectedCharacterId = character.id;
          keyboardFocusedIndex = index;
          Logger::info("Selected character: " + character.name);
        }

        if (ImGui::IsItemHovered()) {
          hoveredCharacterId = character.id;
        }

      } else {
        // Fallback: colored button with character name
        ImGui::PushStyleColor(ImGuiCol_Button,
                              ImVec4(character.r / 255.0f, character.g / 255.0f,
                                     character.b / 255.0f, 1.0f));

        bool clicked = ImGui::Button(character.name.c_str(),
                                     ImVec2(portraitSize, portraitSize));

        ImGui::PopStyleColor();

        if (clicked && playable && !(coop && lockedIn)) {
          selectedCharacterId = character.id;
          keyboardFocusedIndex = index;
          Logger::info("Selected character: " + character.name);
        }

        if (ImGui::IsItemHovered()) {
          hoveredCharacterId = character.id;
        }
      }

      // The others on this portrait: a tag each, in their colour. Filled:
      // locked in or holding it; outlined: their mouse is on it.
      if (coop) {
        const ImVec2 ra = ImGui::GetItemRectMin(), rb = ImGui::GetItemRectMax();
        ImDrawList* marks = ImGui::GetWindowDrawList();
        int tag = 0;
        for (uint32_t id : humans) {
          if (id == localId) continue;
          const uint32_t locked = lockedOf(id);
          const auto cur = arena->lobbyCursors().find(id);
          const bool known = cur != arena->lobbyCursors().end();
          const bool isLocked = locked == character.id;
          const bool holding =
              locked == 0 && known && cur->second.pickId == character.id;
          const bool looking = known && cur->second.hoverId == character.id;
          if (!isLocked && !holding && !looking) continue;
          const ImU32 colour = slotColour(id);
          const float inset = 1.0f + 4.0f * tag;
          marks->AddRect(ImVec2(ra.x + inset, ra.y + inset),
                         ImVec2(rb.x - inset, rb.y - inset), colour, 0.0f, 0,
                         isLocked || holding ? 3.0f : 1.5f);
          const std::string label = slotName(id) + (isLocked  ? " IN"
                                                    : holding ? ""
                                                              : "?");
          const ImVec2 size = ImGui::CalcTextSize(label.c_str());
          const ImVec2 ta(ra.x + 4.0f, ra.y + 4.0f + 18.0f * tag);
          const ImVec2 tb(ta.x + size.x + 8.0f, ta.y + size.y + 2.0f);
          if (isLocked || holding) {
            marks->AddRectFilled(ta, tb, colour, 3.0f);
            marks->AddText(ImVec2(ta.x + 4.0f, ta.y + 1.0f),
                           IM_COL32(10, 10, 16, 255), label.c_str());
          } else {
            marks->AddRectFilled(ta, tb, IM_COL32(10, 10, 16, 220), 3.0f);
            marks->AddRect(ta, tb, colour, 3.0f);
            marks->AddText(ImVec2(ta.x + 4.0f, ta.y + 1.0f), colour,
                           label.c_str());
          }
          tag++;
        }
      }

      // Show character name tooltip on hover
      if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::Text("%s", character.name.c_str());
        if (taken) {
          ImGui::TextUnformatted(Text::cstr(Text::Id::CharSelArchetypeTaken));
        } else if (hasRole && needsKeyboard(character.id)) {
          ImGui::TextUnformatted(Text::cstr(Text::Id::CharSelKeyboardOnly));
        } else if (!playable) {
          ImGui::TextUnformatted(Text::cstr(Text::Id::CharSelKitInDevelopment));
        }
        ImGui::EndTooltip();
      }

      ImGui::PopID();
    }
  }

  ImGui::End();
  ImGui::PopStyleVar();

  // The crew, under the grid: who each player is and what they are doing.
  if (coop) {
    ImGui::SetNextWindowPos(ImVec2(30, 96 + gridHeight + 8.0f),
                            ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(windowSize.x - 60.0f, crewRowHeight),
                             ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.85f);
    ImGui::Begin("##Crew", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoSavedSettings);
    ImDrawList* crewDl = ImGui::GetWindowDrawList();
    const float columns =
        static_cast<float>(std::max<size_t>(4, humans.size()));
    const float columnWidth =
        (ImGui::GetContentRegionAvail().x + style.ItemSpacing.x) / columns;
    const ImVec2 origin = ImGui::GetCursorPos();
    for (size_t i = 0; i < humans.size(); i++) {
      const uint32_t id = humans[i];
      const bool me = id == localId;
      ImGui::SetCursorPos(ImVec2(origin.x + columnWidth * i, origin.y));
      ImGui::BeginGroup();
      const ImVec2 sw = ImGui::GetCursorScreenPos();
      crewDl->AddRectFilled(ImVec2(sw.x, sw.y + 2.0f),
                            ImVec2(sw.x + 12.0f, sw.y + 14.0f), slotColour(id),
                            2.0f);
      ImGui::Dummy(ImVec2(16.0f, 14.0f));
      ImGui::SameLine();
      std::string title = slotName(id);
      const bool host = !hosted && match->hostId == id;
      if (host || me) {
        title += " (";
        if (host) title += Text::get(Text::Id::LobbyCrewHost);
        if (host && me) title += ", ";
        if (me) title += Text::get(Text::Id::LobbyCrewYou);
        title += ")";
      }
      ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(slotColour(id)), "%s",
                         title.c_str());
      // Locked in (the server has it), holding, looking, or choosing.
      const uint32_t locked = lockedOf(id);
      uint32_t holding = 0, looking = 0;
      if (me) {
        holding = selectedCharacterId;
        looking = hoveredCharacterId;
      } else {
        const auto cur = arena->lobbyCursors().find(id);
        if (cur != arena->lobbyCursors().end()) {
          holding = cur->second.pickId;
          looking = cur->second.hoverId;
        }
      }
      const std::string status =
          locked != 0
              ? Text::fmt(Text::Id::LobbyCrewLocked, {{"name", nameOf(locked)}})
          : holding != 0 ? Text::fmt(Text::Id::LobbyCrewHolding,
                                     {{"name", nameOf(holding)}})
          : looking != 0 ? Text::fmt(Text::Id::LobbyCrewLooking,
                                     {{"name", nameOf(looking)}})
                         : Text::get(Text::Id::LobbyCrewChoosing);
      if (locked != 0) {
        ImGui::TextColored(ImVec4(0.6f, 1.0f, 0.7f, 1.0f), "%s",
                           status.c_str());
      } else {
        ImGui::TextDisabled("%s", status.c_str());
      }
      ImGui::EndGroup();
    }
    ImGui::End();
  }

  // RIGHT: character sheet (art + kit)
  ImGui::SetNextWindowPos(ImVec2(windowSize.x - 30, 96), ImGuiCond_Always,
                          ImVec2(1.0f, 0.0f));
  ImGui::SetNextWindowSize(ImVec2(previewWidth, gridHeight), ImGuiCond_Always);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

  ImGui::Begin("Character Preview", nullptr,
               ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar);

  uint32_t shownCharacterId =
      selectedCharacterId != 0 ? selectedCharacterId : hoveredCharacterId;
  const CharacterDefinition* shown =
      shownCharacterId != 0 ? registry.getCharacter(shownCharacterId) : nullptr;
  if (shown) {
    const Arena::KitInfo* kit = Arena::kitInfo(shown->id);

    // Art on the left, identity on the right
    Texture* art =
        TextureManager::instance().get(shown->getCharacterPreviewPath());
    const float artW = std::min(150.0f, previewWidth * 0.34f);
    const float artH = artW * 1.5f;
    ImVec2 artPos = ImGui::GetCursorPos();
    if (art && art->isLoaded()) {
      ImGui::Image((ImTextureID)(intptr_t)art->getID(), ImVec2(artW, artH));
    } else {
      ImGui::Dummy(ImVec2(artW, artH));
    }
    ImGui::SetCursorPos(ImVec2(artPos.x + artW + 14.0f, artPos.y));
    ImGui::BeginGroup();
    ImGui::SetWindowFontScale(1.6f);
    ImGui::Text("%s", shown->name.c_str());
    ImGui::SetWindowFontScale(1.0f);
    if (kit) {
      ImGui::TextColored(ImVec4(0.8f, 0.85f, 1.0f, 1.0f), "%s", kit->title);
      ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "%s",
                         Arena::archetypeName(Arena::crewRole(*kit)));
      ImGui::TextUnformatted(
          Text::fmt(Text::Id::CharSelStats,
                    {{"health", Text::num(kit->maxHealth, 0)},
                     {"speed", Text::num(kit->moveSpeed, 0)}})
              .c_str());
      ImGui::Spacing();
      ImGui::PushTextWrapPos(previewWidth - style.WindowPadding.x);
      if (Arena::kitInTheWorks(shown->id)) {
        ImGui::TextDisabled("%s", Text::cstr(Text::Id::HeroesKitSoon));
        ImGui::TextDisabled("%s", Text::cstr(Text::Id::HeroesKitSoonNote));
      } else {
        ImGui::TextColored(
            ImVec4(1.0f, 0.86f, 0.5f, 1.0f), "%s",
            Text::fmt(Text::Id::HudPassive, {{"name", kit->passiveName}})
                .c_str());
        ImGui::TextUnformatted(kit->passiveDescription);
      }
      ImGui::PopTextWrapPos();
    } else {
      ImGui::TextDisabled("%s", Text::cstr(Text::Id::CharSelConceptOnly));
      ImGui::PushTextWrapPos(previewWidth - style.WindowPadding.x);
      ImGui::TextWrapped("%s", Text::cstr(Text::Id::CharSelConceptBody));
      ImGui::PopTextWrapPos();
    }
    ImGui::EndGroup();

    // Below the art, or below the passive when its text runs longer.
    ImGui::SetCursorPos(ImVec2(
        artPos.x, std::max(artPos.y + artH + 10.0f, ImGui::GetCursorPosY())));
    ImGui::Separator();
    if (kit && !Arena::kitInTheWorks(shown->id)) {
      const char* keys[4] = {Text::cstr(Text::Id::CharSelKeyLmb),
                             Text::cstr(Text::Id::CharSelKeyRmbHold),
                             Text::cstr(Text::Id::CharSelKeyQ),
                             Text::cstr(Text::Id::CharSelKeyShift)};
      for (int slot = 0; slot < Arena::KIT_SLOT_COUNT; slot++) {
        const Arena::AbilityInfo& ability = kit->abilities[slot];
        ImGui::TextColored(ImVec4(1.0f, 0.86f, 0.5f, 1.0f), "%s", keys[slot]);
        ImGui::SameLine(96.0f);
        ImGui::PushTextWrapPos(previewWidth - style.WindowPadding.x);
        ImGui::TextUnformatted(ability.name);
        ImGui::PopTextWrapPos();
        if (ability.cooldownMs >= 1000.0f) {
          ImGui::SameLine();
          ImGui::TextDisabled(
              "%s", Text::fmt(Text::Id::CharSelCooldown,
                              {{"seconds",
                                Text::num(ability.cooldownMs / 1000.0f, 0)}})
                        .c_str());
        }
        ImGui::PushTextWrapPos(previewWidth - style.WindowPadding.x);
        ImGui::TextColored(ImVec4(0.78f, 0.8f, 0.86f, 1.0f), "%s",
                           ability.description);
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
      }
      ImGui::TextDisabled("%s", Text::cstr(Text::Id::CharSelCoreHint));
    }
  } else {
    ImGui::SetWindowFontScale(1.2f);
    ImGui::TextWrapped("%s", Text::cstr(Text::Id::CharSelPickHint));
    ImGui::SetWindowFontScale(1.0f);
  }

  ImGui::End();
  ImGui::PopStyleVar();

  // BOTTOM CENTER: Confirm button
  ImGui::SetNextWindowPos(ImVec2(windowSize.x / 2, windowSize.y - 50),
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowBgAlpha(0.8f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

  ImGui::Begin("##ConfirmSelection", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize);

  selectedKit = Arena::kitInfo(selectedCharacterId);
  if (coop && lockedIn) {
    // Locked in: change your mind, and (the host) start the run.
    if (ImGui::Button(Text::cstr(Text::Id::LobbyChangeHero), ImVec2(200, 50))) {
      CharacterSelectionState::instance().reset();
      clientPrediction->resetCharacterSelection();
    }
  } else if (selectedKit && !Arena::isOnRoster(selectedCharacterId)) {
    // An old kit, off the roster until it is redesigned.
    ImGui::BeginDisabled();
    ImGui::Button("Being redesigned", ImVec2(300, 50));
    ImGui::EndDisabled();
  } else if (selectedKit &&
             roleTaken(arena, localId, Arena::crewRole(*selectedKit))) {
    ImGui::BeginDisabled();
    ImGui::Button(Text::cstr(Text::Id::CharSelArchetypeTaken), ImVec2(300, 50));
    ImGui::EndDisabled();
  } else if (selectedKit && padLockedOut(selectedCharacterId)) {
    ImGui::BeginDisabled();
    ImGui::Button(Text::cstr(Text::Id::CharSelKeyboardOnly), ImVec2(300, 50));
    ImGui::EndDisabled();
  } else if (selectedKit) {
    if (ImGui::Button(
            Text::cstr(coop ? Text::Id::LobbyLockIn : Text::Id::CharSelConfirm),
            ImVec2(coop ? 200 : 300, 50))) {
      // First the role page; it commits the pick (renderRoleBrief).
      roleBriefFor = selectedCharacterId;
    }
  } else {
    ImGui::BeginDisabled();
    ImGui::Button(Text::cstr(Text::Id::CharSelSelectPrompt), ImVec2(300, 50));
    ImGui::EndDisabled();
  }
  if (coop) {
    ImGui::SameLine();
    if (isHost) {
      // The server starts only once the host's own pick has landed.
      const bool canStart = lockedOf(localId) != 0;
      ImGui::BeginDisabled(!canStart);
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.55f, 0.3f, 1.0f));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                            ImVec4(0.28f, 0.68f, 0.38f, 1.0f));
      if (ImGui::Button(Text::cstr(Text::Id::LobbyStart), ImVec2(200, 50))) {
        PlayerReadyPacket packet;
        packet.ready = 1;
        packet.admin = AdminMode::enabled() ? 1 : 0;
        clientPrediction->sendToServer(serialize(packet));
      }
      ImGui::PopStyleColor(2);
      ImGui::EndDisabled();
      ImGui::TextDisabled("%s",
                          Text::cstr(canStart ? Text::Id::LobbyCpuFill
                                              : Text::Id::LobbyLockFirst));
    } else if (startView.waitingForCrew) {
      // Not an admin: the run starts by itself at a full crew. Say what it
      // is waiting for.
      ImGui::AlignTextToFramePadding();
      ImGui::TextColored(
          ImVec4(1.0f, 0.9f, 0.6f, 1.0f), "%s",
          Text::fmt(Text::Id::LobbyWaitingCrew,
                    {{"locked", humansLocked}, {"needed", match->crewNeeded}})
              .c_str());
    } else {
      ImGui::AlignTextToFramePadding();
      ImGui::TextColored(ImVec4(1.0f, 0.9f, 0.6f, 1.0f), "%s",
                         Text::fmt(Text::Id::LobbyWaitingFor,
                                   {{"slot", slotName(match->hostId)}})
                             .c_str());
    }
  }

  ImGui::End();
  ImGui::PopStyleVar();

  // Tell the others what we are looking at and holding (only on a change).
  if (inLobby) {
    assert(hoveredCharacterId < 256 && selectedCharacterId < 256);
    const auto hover = static_cast<uint8_t>(hoveredCharacterId);
    const auto pick = static_cast<uint8_t>(lockedIn ? 0 : selectedCharacterId);
    if (hover != sentHover || pick != sentPick) {
      LobbyCursorPacket cursor;
      cursor.hoverId = hover;
      cursor.pickId = pick;
      clientPrediction->sendToServer(serialize(cursor));
      sentHover = hover;
      sentPick = pick;
    }
  }
}

namespace {

struct RoleText {
  Text::Id job, how, moment;
};

RoleText roleText(Arena::Archetype role) {
  switch (role) {
    case Arena::Archetype::Defender:
      return {Text::Id::RoleDefenderJob, Text::Id::RoleDefenderHow,
              Text::Id::RoleDefenderMoment};
    case Arena::Archetype::Winger:
      return {Text::Id::RoleWingerJob, Text::Id::RoleWingerHow,
              Text::Id::RoleWingerMoment};
    case Arena::Archetype::Striker:
      return {Text::Id::RoleStrikerJob, Text::Id::RoleStrikerHow,
              Text::Id::RoleStrikerMoment};
    case Arena::Archetype::Playmaker:
      return {Text::Id::RolePlaymakerJob, Text::Id::RolePlaymakerHow,
              Text::Id::RolePlaymakerMoment};
  }
  assert(false && "a crew role has role text");
  return {Text::Id::RoleDefenderJob, Text::Id::RoleDefenderHow,
          Text::Id::RoleDefenderMoment};
}

}  // namespace

void UISystem::renderRoleBrief(bool coop, const MatchStatePacket* match) {
  const CharacterDefinition* hero =
      CharacterRegistry::instance().getCharacter(roleBriefFor);
  const Arena::KitInfo* kit = Arena::kitInfo(roleBriefFor);
  if (!hero || !kit) {
    roleBriefFor = 0;
    return;
  }
  const RoleText words = roleText(Arena::crewRole(*kit));
  const ImVec2 screen = ImGui::GetIO().DisplaySize;
  const ImVec4 gold(1.0f, 0.82f, 0.35f, 1.0f);

  // Under the screen's title, as tall as what it says.
  const float width = std::min(900.0f, screen.x - 60.0f);
  ImGui::SetNextWindowPos(ImVec2(screen.x * 0.5f, 110.0f), ImGuiCond_Always,
                          ImVec2(0.5f, 0.0f));
  ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0.0f),
                                      ImVec2(width, screen.y - 200.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f, 18.0f));
  ImGui::Begin("##RoleBrief", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                   ImGuiWindowFlags_AlwaysAutoResize);

  // Art on the left, the role on the right.
  Texture* art =
      TextureManager::instance().get(hero->getCharacterPreviewPath());
  const float artW = 220.0f;
  if (art && art->isLoaded()) {
    ImGui::Image((ImTextureID)(intptr_t)art->getID(),
                 ImVec2(artW, artW * 1.5f));
    ImGui::SameLine(0.0f, 24.0f);
  }
  ImGui::BeginGroup();
  ImGui::SetWindowFontScale(1.8f);
  ImGui::TextUnformatted(
      Text::fmt(Text::Id::RoleBriefTitle,
                {{"hero", hero->name},
                 {"role", Arena::archetypeName(Arena::crewRole(*kit))}})
          .c_str());
  ImGui::SetWindowFontScale(1.0f);
  ImGui::Spacing();
  ImGui::TextColored(gold, "%s", Text::cstr(Text::Id::RoleBriefJobHeading));
  ImGui::SetWindowFontScale(1.25f);
  ImGui::TextWrapped("%s", Text::cstr(words.job));
  ImGui::SetWindowFontScale(1.0f);
  ImGui::Spacing();
  ImGui::TextColored(gold, "%s", Text::cstr(Text::Id::RoleBriefHowHeading));
  // One line a tip, separated by '|' in the text table.
  const std::string how = Text::get(words.how);
  size_t from = 0;
  while (from <= how.size()) {
    const size_t bar = how.find('|', from);
    const std::string tip = how.substr(
        from, bar == std::string::npos ? std::string::npos : bar - from);
    ImGui::Bullet();
    ImGui::TextWrapped("%s", tip.c_str());
    if (bar == std::string::npos) break;
    from = bar + 1;
  }
  ImGui::Spacing();
  ImGui::TextColored(gold, "%s", Text::cstr(Text::Id::RoleBriefMomentHeading));
  ImGui::TextWrapped("%s", Text::cstr(words.moment));
  ImGui::Spacing();
  ImGui::TextColored(gold, "%s", Text::cstr(Text::Id::RoleBriefCrewHeading));
  // A tester on a hosted run is never told about CPU heroes (admin mode off).
  const bool noCpuTalk =
      match && match->crewNeeded > 0 && !AdminMode::enabled();
  for (auto role : Arena::CREW_ROLES) {
    if (role == Arena::crewRole(*kit)) continue;
    std::string who;
    if (match) {
      for (const auto& p : match->players) {
        const Arena::KitInfo* theirs = Arena::kitInfo(p.characterId);
        if (!theirs || Arena::crewRole(*theirs) != role) continue;
        const CharacterDefinition* c =
            CharacterRegistry::instance().getCharacter(p.characterId);
        if (c) who = c->name + (isCpuPlayer(p.playerId) ? " (CPU)" : "");
      }
    }
    if (who.empty() && noCpuTalk) {
      who = Text::get(Text::Id::LobbyOpen);  // a tester: no CPU heroes here
    }
    if (who.empty()) {
      // Nobody holds it yet: the CPU will, with the roster's hero.
      for (uint32_t id : Arena::charactersForRole(role)) {
        const CharacterDefinition* c =
            CharacterRegistry::instance().getCharacter(id);
        if (c && Arena::isOnRoster(id) && !Arena::kitInTheWorks(id)) {
          who = c->name + " (CPU)";
          break;
        }
      }
    }
    if (who.empty()) continue;
    ImGui::TextUnformatted(
        Text::fmt(Text::Id::RoleBriefCrewLine,
                  {{"role", Arena::archetypeName(role)}, {"hero", who}})
            .c_str());
  }
  if (!noCpuTalk) {
    ImGui::TextDisabled("%s", Text::cstr(Text::Id::RoleBriefCrewCpu));
  }
  ImGui::EndGroup();
  ImGui::End();
  ImGui::PopStyleVar();

  // The two ways on, under the page.
  ImGui::SetNextWindowPos(ImVec2(screen.x * 0.5f, screen.y - 50.0f),
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowBgAlpha(0.8f);
  ImGui::Begin("##RoleBriefButtons", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize);
  if (ImGui::Button(Text::cstr(Text::Id::RoleBriefBack), ImVec2(260, 50))) {
    roleBriefFor = 0;
  }
  ImGui::SameLine();
  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.55f, 0.3f, 1.0f));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                        ImVec4(0.28f, 0.68f, 0.38f, 1.0f));
  if (ImGui::Button(
          Text::cstr(coop ? Text::Id::LobbyLockIn : Text::Id::RoleBriefStart),
          ImVec2(260, 50))) {
    // Save the pick (the server hears of it on the next update). Alone:
    // straight in. Co-op: back on the lobby, locked in, until the host
    // starts.
    CharacterSelectionState::instance().setSelectedCharacter(roleBriefFor);
    roleBriefFor = 0;
    if (!coop) GameStateManager::instance().transitionTo(GameState::Playing);
  }
  ImGui::PopStyleColor(2);
  ImGui::End();
}

void UISystem::choosePlay(CampHome::Choice choice, bool focusPlay) {
  homeChoice = choice;
  homeLine.clear();
  if (focusPlay) homeFocus = CampMenu::Item::Play;
}

namespace {

// GAMBIT_CAMP="Isaac,Volgore,Judas,Zephyr@2.4": hold the home screen's
// picture on this crew at this second, with no menu, to look at the art
// (tools/home/camp/README.md). A test hook; an empty name is an empty seat.
struct CampStill {
  std::array<std::string, Camp::SEATS> heroes;
  float seconds = 0;
};
const std::optional<CampStill>& campStill() {
  static const std::optional<CampStill> still = [] {
    std::optional<CampStill> made;
    const char* asked = std::getenv("GAMBIT_CAMP");
    if (!asked) return made;
    made.emplace();
    const std::string text = asked;
    const size_t at = text.find('@');
    std::istringstream names(text.substr(0, at));
    for (std::string& hero : made->heroes) std::getline(names, hero, ',');
    if (at != std::string::npos) {
      made->seconds = static_cast<float>(std::atof(text.c_str() + at + 1));
    }
    return made;
  }();
  return still;
}

}  // namespace

// The camp (include/CampHome.h): the crew round the fire, what to play and
// Play, over the painted scene.
void UISystem::renderHomeScreen() {
  const HomeScreen::Platform platform = HomeScreen::thisPlatform();
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  const float scale = std::clamp(display.y / 720.0f, 1.0f, 2.0f);
  const HostAddress::Parsed saved = HostAddress::parse(settings.hostAddress);
  if (!homeChoice) {
    homeChoice = CampHome::startingChoice(platform, HomeScreen::embeddedServer,
                                          saved.ok);
  }

  // Focus goes to Play when the screen first shows (or comes back from hero
  // select), and back to the button that opened a panel when it closes.
  if (lastRenderedState != GameState::MainMenu && !homeFocus) {
    homeFocus = CampMenu::Item::Play;
  } else if (homeHadHeroes && !showHeroes) {
    homeFocus = CampMenu::Item::Heroes;
  } else if (homeHadSettings && !showSettings) {
    homeFocus = CampMenu::Item::Settings;
  }
  homeHadHeroes = showHeroes;
  homeHadSettings = showSettings;

  drawCamp();
  if (campStill()) return;
  // The Heroes page covers the screen, so the menu under it takes no focus.
  if (showHeroes) {
    renderHeroesPage();
    return;
  }
  if (pick) {
    renderPick();
    return;
  }

  CampMenu::Input menu;
  menu.choices = CampHome::choices(platform);
  menu.chosen = *homeChoice;
  menu.hasQuit = HomeScreen::hasQuit(platform);
#ifndef __EMSCRIPTEN__
  const bool joining = directJoin.trying();
#else
  const bool joining = false;
#endif
  const bool linkDown =
      reconnect && reconnect->phase() == ClientReconnect::Phase::Retrying;
  // One line: the attempt in flight, else the link, else the last answer.
  if (joining) {
    menu.line =
        Text::fmt(Text::Id::LobbyDirectTrying, {{"host", directAddress}});
    menu.cancel = true;
  } else if (linkDown) {
    menu.line = Text::get(Text::Id::LobbyLinkLost);
    menu.problem = true;
  } else {
    menu.line = homeLine;
    menu.problem = true;
  }
  if (!showSettings) {
    menu.focus = homeFocus;
    homeFocus.reset();
  }
  if (camp.ready() && !joining) {
    const uint32_t hero = yourHero();
    menu.you = CampMenu::yourSeat(
        camp.layout(), Camp::seatOf(Arena::crewRole(*Arena::kitInfo(hero))),
        CharacterRegistry::instance().getCharacter(hero)->name);
  }
  const CampMenu::Result result = CampMenu::draw(menu);
  if (result.moveFocus && !showSettings) homeFocus = result.moveFocus;

  if (!pollDirectJoin(scale)) return;  // this window is closing
  if (showSettings || !result.pressed || !Title::homeAccepts(currentTime)) {
    return;
  }
  switch (*result.pressed) {
    case CampMenu::Item::Solo:
      choosePlay(CampHome::Choice::Solo, true);
      break;
    case CampMenu::Item::Training:
      choosePlay(CampHome::Choice::Training, true);
      break;
    case CampMenu::Item::Direct:
      choosePlay(CampHome::Choice::Direct, true);
      break;
    case CampMenu::Item::Dungeon:
      choosePlay(CampHome::Choice::Dungeon, true);
      break;
    case CampMenu::Item::Play:
      play(*homeChoice);
      break;
    case CampMenu::Item::ChangeHero:
      openPick();
      break;
    case CampMenu::Item::Cancel:
#ifndef __EMSCRIPTEN__
      directJoin.cancel();
      PasswordAuth::wipe(directPassword);
#endif
      homeFocus = CampMenu::Item::Play;  // the button had it
      break;
    case CampMenu::Item::Heroes:
      showHeroes = true;
      heroesPage = HeroesPage::State{};
      heroesPage.selected = yourHero();
      break;
    case CampMenu::Item::Settings:
      showSettings = true;
      break;
    case CampMenu::Item::Quit:
      Logger::info("Quit: the Quit button (home screen)");
      window->close();
      break;
  }
}

// The scene and the names under the seats, behind every window.
void UISystem::drawCamp() {
  if (const auto& still = campStill()) {
    CampScene::Frame frame;
    frame.seconds = still->seconds;
    frame.heroes = still->heroes;
    camp.draw(ImGui::GetBackgroundDrawList(), frame);
    return;
  }
  std::vector<CampHome::Other> others;
  const ArenaClient* arena = arenaView ? arenaView->arenaClient() : nullptr;
  if (arena && arena->hasMatch() && clientPrediction) {
    for (const auto& player : arena->match().players) {
      if (player.playerId == clientPrediction->getLocalPlayerId() ||
          isCpuPlayer(player.playerId)) {
        continue;
      }
      others.push_back(
          {Text::fmt(Text::Id::LobbyPlayer,
                     {{"number", std::to_string(player.playerId)}}),
           player.characterId});
    }
  }
  // The hero being tried sits down at once.
  const bool trying = pick && pick->step == CampPick::Step::Hero;
  const auto crew =
      CampHome::crew(trying ? pick->hero : yourHero(), *homeChoice, others);

  CampScene::Frame frame;
  frame.seconds = currentTime;
  // In and out of the pick screen in a quarter of a second.
  const float step = ImGui::GetIO().DeltaTime / 0.25f;
  pickShown = std::clamp(pickShown + (pick ? step : -step), 0.0f, 1.0f);
  if (pick) pickSeat = pick->seat;
  frame.picking = pickShown * pickShown * (3.0f - 2.0f * pickShown);
  frame.glowSeat = pickSeat;
  const ImVec4 glow = ImGui::ColorConvertU32ToFloat4(
      CampStyle::roleColour(Camp::SEAT_ROLES[pickSeat]));
  frame.glow[0] = glow.x;
  frame.glow[1] = glow.y;
  frame.glow[2] = glow.z;
  const ImGuiIO& io = ImGui::GetIO();
  if (ImGui::IsMousePosValid()) {
    frame.lookX = io.MousePos.x / io.DisplaySize.x * 2.0f - 1.0f;
    frame.lookY = io.MousePos.y / io.DisplaySize.y * 2.0f - 1.0f;
  }
  std::array<CampMenu::SeatLabel, Camp::SEATS> labels;
  for (int i = 0; i < Camp::SEATS; i++) {
    const CampHome::Seat& seat = crew[i];
    const CharacterDefinition* hero =
        seat.hero ? CharacterRegistry::instance().getCharacter(seat.hero)
                  : nullptr;
    if (hero) {
      frame.heroes[i] = hero->name;
      labels[i].hero = hero->name;
    }
    switch (seat.who) {
      case CampHome::Who::Nobody:
        break;
      case CampHome::Who::You:
        labels[i].name = LobbyScreen::playerName();
        break;
      case CampHome::Who::Player:
        labels[i].name = seat.name;
        break;
      case CampHome::Who::Cpu:
        labels[i].name = Text::get(Text::Id::HomeCpu);
        break;
      case CampHome::Who::Open:
        labels[i].name = Text::get(Text::Id::LobbyOpen);
        labels[i].dim = true;
        break;
    }
  }
  camp.draw(ImGui::GetBackgroundDrawList(), frame);
  if (camp.ready() && pickShown <= 0.0f) {
    CampMenu::drawCrew(camp.layout(), labels);
  }
}

uint32_t UISystem::yourHero() const {
  return CampHome::yourHero(static_cast<uint32_t>(settings.lastHero));
}

void UISystem::openPick() {
  pick = CampPick::open(yourHero());
  homeLine.clear();
}

void UISystem::renderPick() {
  CampPick::Context context;
  const Camp::Layout& layout = camp.layout();
  const ArenaClient* arena = arenaView ? arenaView->arenaClient() : nullptr;
  for (int i = 0; i < Camp::SEATS; i++) {
    const Camp::Figure* usual =
        layout.hero(CharacterRegistry::instance()
                        .getCharacter(CampHome::CPU_HEROES[i])
                        ->name);
    context.seatX[i] = (usual ? usual->x : layout.seatX[i]) / Camp::PICTURE_W;
    context.taken[i] = roleTaken(arena, clientPrediction->getLocalPlayerId(),
                                 Camp::SEAT_ROLES[i]);
  }
  context.locked = [](uint32_t hero) {
    return padLockedOut(hero) ? Text::cstr(Text::Id::CharSelKeyboardOnly)
                              : nullptr;
  };
  context.icon = HeroArt::icon;
  context.snap = HeroArt::snap;
  const CampPick::Result result = CampPick::draw(*pick, context);
  if (result.abilities) {
    heroesPage = HeroesPage::State{};
    heroesPage.selected = pick->hero;
    showHeroes = true;
  } else if (result.chosen != 0) {
    if (settings.lastHero != static_cast<int>(result.chosen)) {
      settings.lastHero = static_cast<int>(result.chosen);
      settings.save(Settings::path());
    }
    pick.reset();
    homeFocus = CampMenu::Item::Play;
  } else if (result.leave) {
    pick.reset();
    homeFocus = CampMenu::Item::ChangeHero;
  }
}

void UISystem::startRun() {
  const uint32_t hero = yourHero();
  const ArenaClient* arena = arenaView ? arenaView->arenaClient() : nullptr;
  if (arena && arena->hasMatch()) {
    for (const auto& player : arena->match().players) {
      if (player.playerId == clientPrediction->getLocalPlayerId() ||
          isCpuPlayer(player.playerId)) {
        continue;
      }
      GameStateManager::instance().transitionTo(GameState::CharacterSelect);
      return;
    }
  }
  if (padLockedOut(hero)) {
    homeLine = Text::fmt(
        Text::Id::HomeNeedsKeyboard,
        {{"hero", CharacterRegistry::instance().getCharacter(hero)->name}});
    return;
  }
  CharacterSelectionState::instance().setSelectedCharacter(hero);
  GameStateManager::instance().transitionTo(GameState::Playing);
}

// Start what Play is on.
void UISystem::play(CampHome::Choice choice) {
  homeLine.clear();
  LobbyScreen::Mode mode = LobbyScreen::Mode::Direct;
  switch (choice) {
    case CampHome::Choice::Dungeon:
      startRun();
      return;
    case CampHome::Choice::Solo:
      if (HomeScreen::soloAction(HomeScreen::embeddedServer,
                                 MatchDirector::instanceMode) ==
          HomeScreen::SoloAction::GoToHeroSelect) {
        startRun();
        return;
      }
#ifndef __EMSCRIPTEN__
      if (startSoloClient()) {
        window->close();  // only once the new process is running
        return;
      }
#endif
      homeLine = Text::get(Text::Id::HomeSoloFailed);
      return;
    case CampHome::Choice::Training:
      mode = LobbyScreen::Mode::Training;
      break;
    case CampHome::Choice::Direct:
      break;
  }

  LobbyScreen::Link link = LobbyScreen::Link::Online;
  if (reconnect) {
    link = reconnect->phase() == ClientReconnect::Phase::Retrying
               ? LobbyScreen::Link::Retrying
           : reconnect->phase() == ClientReconnect::Phase::GaveUp
               ? LobbyScreen::Link::GaveUp
               : LobbyScreen::Link::Online;
  }
  const HostAddress::Parsed saved = HostAddress::parse(settings.hostAddress);
#ifndef __EMSCRIPTEN__
  const bool joining = directJoin.trying();
#else
  const bool joining = false;
#endif
  const bool training =
      MatchDirector::trainingMode && !MatchDirector::tutorialMode;
  switch (LobbyScreen::modeAction(mode, HomeScreen::embeddedServer, training,
                                  link, saved.ok, joining)) {
    case LobbyScreen::Action::None:
      break;
    case LobbyScreen::Action::RelaunchTraining:
#ifndef __EMSCRIPTEN__
      if (startTrainingClient()) {
        window->close();  // only once the new process is running
        break;
      }
#endif
      homeLine = Text::get(Text::Id::LobbyTrainingFailed);
      break;
    case LobbyScreen::Action::GoToHeroSelect:
      if (mode == LobbyScreen::Mode::Training) {
        startRun();
      } else {
        // A lobby with others in it: everyone locks in there.
        GameStateManager::instance().transitionTo(GameState::CharacterSelect);
      }
      break;
    case LobbyScreen::Action::RetryLink:
      reconnect->retry(steadyMs());  // the line shows while it tries
      break;
    case LobbyScreen::Action::LinkLost:
      break;  // the line is already up
    case LobbyScreen::Action::NoAddress:
      homeLine = Text::get(Text::Id::LobbyNoAddress);
      break;
    case LobbyScreen::Action::Joining:
      break;  // the line is already up, with Cancel
    case LobbyScreen::Action::JoinHost:
#ifndef __EMSCRIPTEN__
      directAddress = HostAddress::display(saved);
      Logger::info("Direct: trying " + directAddress);
      directJoin.start(saved.host, saved.port);
      directPassword.clear();
#endif
      break;
  }
}

// Direct's attempt, once it has an answer (the window never waited for it),
// and its password panel. False when a new client took over and this window
// is closing.
bool UISystem::pollDirectJoin(float scale) {
#ifndef __EMSCRIPTEN__
  if (passwordPrompt) drawPasswordPanel(scale);
  switch (directJoin.state()) {
    case DirectJoin::State::Reached: {
      directJoin.cancel();
      const bool started = startDirectClient(directAddress, directPassword);
      PasswordAuth::wipe(directPassword);
      if (started) {
        window->close();  // only once the new process is running
        return false;
      }
      homeLine = Text::get(Text::Id::LobbyDirectLaunchFailed);
      break;
    }
    case DirectJoin::State::NeedsPassword:
    case DirectJoin::State::WrongPassword:
    case DirectJoin::State::TooManyTries:
      // Ask (again): the host wants a password, or did not take that one.
      passwordNote = directJoin.state() == DirectJoin::State::WrongPassword ? 1
                     : directJoin.state() == DirectJoin::State::TooManyTries
                         ? 2
                         : 0;
      directJoin.cancel();
      PasswordAuth::wipe(directPassword);
      passwordPrompt = true;
      passwordOpen = true;
      break;
    case DirectJoin::State::NotFound:
    case DirectJoin::State::NoAnswer:
      homeLine = Text::fmt(directJoin.state() == DirectJoin::State::NotFound
                               ? Text::Id::LobbyDirectNotFound
                               : Text::Id::LobbyDirectNoAnswer,
                           {{"host", directAddress}});
      directJoin.cancel();
      break;
    default:
      break;
  }
#else
  (void)scale;
#endif
  return true;
}

#ifndef __EMSCRIPTEN__
void UISystem::closePasswordPrompt() {
  passwordPrompt = false;
  PasswordAuth::wipe(passwordBuf, sizeof(passwordBuf));
}

// The panel Direct opens for a host with a password. A modal, so the lobby
// behind it is not reached by keys or pad. A pad cannot type: it says so and
// offers Cancel only (the Settings host field does the same).
void UISystem::drawPasswordPanel(float scale) {
  if (passwordOpen) {
    ImGui::OpenPopup("##DirectPassword");
    passwordOpen = false;
  }
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f, display.y * 0.45f),
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(440.0f * scale, 0.0f));
  const ImGuiWindowFlags flags =
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                      ImVec2(16.0f * scale, 14.0f * scale));
  const bool shown = ImGui::BeginPopupModal("##DirectPassword", nullptr, flags);
  ImGui::PopStyleVar();
  if (!shown) return;
  if (!passwordPrompt) {
    ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return;
  }
  ImGui::TextWrapped(
      "%s", Text::fmt(Text::Id::LobbyPasswordTitle, {{"host", directAddress}})
                .c_str());
  if (passwordNote != 0) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.6f, 0.5f, 1.0f));
    ImGui::TextWrapped(
        "%s", Text::cstr(passwordNote == 1 ? Text::Id::LobbyPasswordWrong
                                           : Text::Id::LobbyPasswordWait));
    ImGui::PopStyleColor();
  }
  ImGui::Spacing();
  bool submit = false;
  const bool padOnly = PadState::active;
  if (padOnly) {
    ImGui::TextWrapped("%s", Text::cstr(Text::Id::LobbyPasswordPad));
  } else {
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    submit = ImGui::InputTextWithHint(
        "##Password", Text::cstr(Text::Id::LobbyPasswordHint), passwordBuf,
        sizeof(passwordBuf),
        ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
  }
  ImGui::Spacing();
  if (!padOnly) {
    if (ImGui::Button(Text::cstr(Text::Id::LobbyPasswordJoin),
                      ImVec2(130.0f * scale, 30.0f * scale))) {
      submit = true;
    }
    ImGui::SameLine();
  }
  const bool cancel = ImGui::Button(Text::cstr(Text::Id::LobbyDirectCancel),
                                    ImVec2(130.0f * scale, 30.0f * scale));
  if (submit && passwordBuf[0] != '\0') {
    // Check it on the attempt's own thread; the text leaves the field now.
    const HostAddress::Parsed saved = HostAddress::parse(settings.hostAddress);
    directPassword = passwordBuf;
    PasswordAuth::wipe(passwordBuf, sizeof(passwordBuf));
    passwordPrompt = false;
    directJoin.start(saved.host, saved.port, DirectJoin::ANSWER_TIMEOUT_MS,
                     directPassword);
    ImGui::CloseCurrentPopup();
  } else if (cancel) {
    closePasswordPrompt();
    homeFocus = CampMenu::Item::Play;
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndPopup();
}
#endif

// The Heroes page (HeroesPage.cpp). Esc and the pad's B close it
// (closeTopOverlay), as does its Back button.
void UISystem::renderHeroesPage() {
  HeroesPage::Context ctx;
  ctx.scheme = PadState::active          ? SlotKeys::Scheme::Controller
               : settings.modernControls ? SlotKeys::Scheme::Modern
                                         : SlotKeys::Scheme::Classic;
  ctx.splash = HeroArt::splash;
  ctx.icon = HeroArt::icon;
  ctx.picture = HeroArt::picture;
  ctx.snap = HeroArt::snap;
  ctx.practiceLocked = [](uint32_t hero) -> const char* {
    // Training runs in a process of its own, which a browser cannot start.
    if (HomeScreen::thisPlatform().browser) {
      return Text::cstr(Text::Id::HeroesPracticeDesktop);
    }
    return padLockedOut(hero) ? Text::cstr(Text::Id::CharSelKeyboardOnly)
                              : nullptr;
  };
  ctx.tutorialLocked = [locked = ctx.practiceLocked](uint32_t hero) {
    return HeroTutorial::available(hero) ? locked(hero)
                                         : Text::cstr(Text::Id::HeroesLater);
  };
  const HeroesPage::Result result =
      HeroesPage::draw(heroesPage, ctx, ImGui::GetIO().DisplaySize);
  if (result.back) {
    showHeroes = false;
    if (pick) pick->takeFocus = true;
  }
  if (result.practice != 0 || result.tutorial != 0) {
    // Training as them: they are your hero from now on, as when you choose
    // one at the camp.
    const uint32_t hero =
        result.practice != 0 ? result.practice : result.tutorial;
    if (settings.lastHero != static_cast<int>(hero)) {
      settings.lastHero = static_cast<int>(hero);
      settings.save(Settings::path());
    }
    showHeroes = false;
    pick.reset();
    if (result.practice != 0) {
      play(CampHome::Choice::Training);
    } else {
      playTutorial();
    }
  }
}

// The hero's lessons: in a process of their own, as Training is, or in this
// one when it is that already (from one hero's tutorial to another's).
void UISystem::playTutorial() {
  homeLine.clear();
  if (MatchDirector::tutorialMode) {
    startRun();
    return;
  }
#ifndef __EMSCRIPTEN__
  if (startTutorialClient()) {
    window->close();  // only once the new process is running
    return;
  }
#endif
  homeLine = Text::get(Text::Id::LobbyTrainingFailed);
}

// Out of the lessons, back to the hero they were about.
void UISystem::leaveTutorial() {
  const uint32_t hero =
      CharacterSelectionState::instance().getSelectedCharacterId();
  CharacterSelectionState::instance().reset();
  clientPrediction->resetCharacterSelection();
  awayCharacterId = 0;
  showHeroes = true;
  heroesPage = HeroesPage::State{};
  heroesPage.selected = hero;
  GameStateManager::instance().transitionTo(GameState::MainMenu);
}

void UISystem::renderMainMenu() {
  // Away from a running match: the Rejoin / Abandon panel below. Otherwise
  // the home screen.
  if (awayCharacterId == 0) {
    renderHomeScreen();
    return;
  }
  // Center the menu window
  ImVec2 center = ImGui::GetMainViewport()->GetCenter();
  ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  const bool away = awayCharacterId != 0;
  ImGui::SetNextWindowSize(
      ImVec2(away ? 380.0f : 300.0f, away ? 300.0f : 200.0f), ImGuiCond_Always);

  ImGui::Begin((Text::get(Text::Id::MenuWindowTitle) + "###MainMenu").c_str(),
               nullptr,
               ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoCollapse);

  ImGui::TextUnformatted(Text::cstr(Text::Id::MenuMainHeading));
  ImGui::Separator();
  ImGui::Spacing();

  if (away) {
    // Issue #52: say plainly that the match is still going without you.
    const ArenaClient* arena = arenaView ? arenaView->arenaClient() : nullptr;
    bool running = true;
    std::string where = Text::get(Text::Id::MenuAwayRunning);
    if (arena && arena->hasMatch()) {
      const MatchStatePacket& match = arena->match();
      switch (arena->phase()) {
        case Arena::MatchPhase::Lobby:
          running = false;
          where = Text::get(Text::Id::MenuAwayEnded);
          break;
        case Arena::MatchPhase::Intro:
          where = Text::get(Text::Id::MenuAwayLanding);
          break;
        case Arena::MatchPhase::Round:
          where = Text::fmt(Text::Id::MenuAwayRound,
                            {{"round", static_cast<int>(match.round)}});
          break;
        case Arena::MatchPhase::Intermission:
          where = Text::fmt(Text::Id::MenuAwayNight,
                            {{"night", static_cast<int>(match.round)}});
          break;
        case Arena::MatchPhase::BossFight:
          where = Text::get(Text::Id::MenuAwayBoss);
          break;
        case Arena::MatchPhase::Victory:
        case Arena::MatchPhase::Defeat:
          where = Text::get(Text::Id::MenuAwayOver);
          break;
      }
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.82f, 0.35f, 1.0f));
    ImGui::TextWrapped("%s", where.c_str());
    ImGui::PopStyleColor();
    if (running) {
      ImGui::TextWrapped("%s", Text::cstr(Text::Id::MenuAwayHint));
    }
    ImGui::Spacing();
    if (ImGui::Button(Text::cstr(running ? Text::Id::MenuRejoin
                                         : Text::Id::MenuPlayAgain),
                      ImVec2(-1, 40))) {
      // The same character again: the server's return-from-menu rules apply
      // (back at the ship; mid-round, abilities start on cooldown).
      CharacterSelectionState::instance().setSelectedCharacter(awayCharacterId);
      awayCharacterId = 0;
      GameStateManager::instance().transitionTo(GameState::Playing);
    }
    ImGui::Spacing();
    if (ImGui::Button(Text::cstr(Text::Id::MenuAbandon), ImVec2(-1, 40))) {
      clientPrediction->sendToServer(serialize(AbandonMatchPacket()));
      awayCharacterId = 0;
      GameStateManager::instance().transitionTo(GameState::CharacterSelect);
    }
  }

  ImGui::Spacing();

  // Settings button
  if (ImGui::Button(Text::cstr(Text::Id::MenuSettings), ImVec2(-1, 40))) {
    showSettings = true;
  }

#ifndef __EMSCRIPTEN__
  ImGui::Spacing();

  // Quit button (not in the browser: see renderTitleScreen)
  if (ImGui::Button(Text::cstr(Text::Id::MenuQuit), ImVec2(-1, 40))) {
    Logger::info("Quit: the Quit button");
    window->close();
  }
#endif

  ImGui::End();
}

namespace {

// A volume slider shown in percent; stores 0..1. Returns true while it
// changes.
bool volumeSlider(const char* label, float* value) {
  int percent = static_cast<int>(std::lround(*value * 100.0f));
  bool changed = ImGui::SliderInt(label, &percent, 0, 100, "%d%%",
                                  ImGuiSliderFlags_AlwaysClamp);
  if (changed) *value = static_cast<float>(percent) / 100.0f;
  return changed;
}

}  // namespace

void UISystem::publishAudio() {
  EventBus::instance().publish(AudioSettingsChangedEvent{
      settings.musicGain(), settings.sfxGain(), settings.sfxCastTints,
      settings.sfxCastBlip, settings.sfxCastCap});
}

void UISystem::renderSettingsPanel() {
  ImVec2 center = ImGui::GetMainViewport()->GetCenter();
  ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(420, 0), ImGuiCond_Always);

  bool open = true;
  ImGui::Begin(
      (Text::get(Text::Id::SettingsWindowTitle) + "###Settings").c_str(), &open,
      ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
          ImGuiWindowFlags_NoCollapse);

  // Changes apply as you drag, so you hear them, and are saved when you let
  // go: there is no Save button to forget.
  ImGui::SeparatorText(Text::cstr(Text::Id::SettingsAudio));
  bool changed = false;
  bool finished = false;
  changed |= volumeSlider(Text::cstr(Text::Id::SettingsMaster),
                          &settings.masterVolume);
  finished |= ImGui::IsItemDeactivatedAfterEdit();
  changed |=
      volumeSlider(Text::cstr(Text::Id::SettingsMusic), &settings.musicVolume);
  finished |= ImGui::IsItemDeactivatedAfterEdit();
  changed |=
      volumeSlider(Text::cstr(Text::Id::SettingsSfx), &settings.sfxVolume);
  finished |= ImGui::IsItemDeactivatedAfterEdit();
  if (ImGui::Checkbox(Text::cstr(Text::Id::SettingsMute), &settings.muted)) {
    changed = true;
    finished = true;
  }
  // Cast sound layering: the tint under a cast, the blip for a cast that
  // draws nothing, and the cap on cast sounds ringing at once.
  {
    const char* tintChoices[] = {Text::cstr(Text::Id::SettingsTintsOff),
                                 Text::cstr(Text::Id::SettingsTintsMine),
                                 Text::cstr(Text::Id::SettingsTintsAll)};
    ImGui::SetNextItemWidth(200);
    if (ImGui::Combo(Text::cstr(Text::Id::SettingsTints),
                     &settings.sfxCastTints, tintChoices, 3)) {
      changed = true;
      finished = true;
    }
    ImGui::SetItemTooltip("%s", Text::cstr(Text::Id::SettingsTintsTip));
    if (ImGui::Checkbox(Text::cstr(Text::Id::SettingsCastBlip),
                        &settings.sfxCastBlip)) {
      changed = true;
      finished = true;
    }
    ImGui::SetItemTooltip("%s", Text::cstr(Text::Id::SettingsCastBlipTip));
    ImGui::SetNextItemWidth(200);
    if (ImGui::SliderInt(Text::cstr(Text::Id::SettingsCastCap),
                         &settings.sfxCastCap, 0, 8, "%d",
                         ImGuiSliderFlags_AlwaysClamp)) {
      changed = true;
    }
    finished |= ImGui::IsItemDeactivatedAfterEdit();
    ImGui::SetItemTooltip("%s", Text::cstr(Text::Id::SettingsCastCapTip));
  }
  if (changed) publishAudio();
  if (finished) settings.save(Settings::path());

  ImGui::SeparatorText(Text::cstr(Text::Id::SettingsControls));
  int scheme = settings.modernControls ? 1 : 0;
  bool schemeChanged =
      ImGui::RadioButton(Text::cstr(Text::Id::SettingsClassic), &scheme, 0);
  ImGui::SetItemTooltip("%s", Text::cstr(Text::Id::SettingsClassicTip));
  schemeChanged |=
      ImGui::RadioButton(Text::cstr(Text::Id::SettingsModern), &scheme, 1);
  ImGui::SetItemTooltip("%s", Text::cstr(Text::Id::SettingsModernTip));
  if (schemeChanged) {
    settings.modernControls = scheme == 1;
    EventBus::instance().publish(
        ControlSchemeChangedEvent{settings.modernControls});
    settings.save(Settings::path());
  }

  if (ImGui::Checkbox(Text::cstr(Text::Id::SettingsTerminalCancel),
                      &settings.terminalRightClickCancels)) {
    MilesTerminalUi::setRightClickCancels(settings.terminalRightClickCancels);
    settings.save(Settings::path());
  }
  ImGui::SetItemTooltip("%s", Text::cstr(Text::Id::SettingsTerminalCancelTip));

  ImGui::SeparatorText(Text::cstr(Text::Id::SettingsDisplay));
#ifndef __EMSCRIPTEN__  // the browser has its own full screen (F11)
  {
    // The window does the change and says so (FullscreenChangedEvent), which
    // saves the choice: Alt+Enter keeps this box right too.
    bool wantFullscreen = settings.fullscreen;
    if (ImGui::Checkbox(Text::cstr(Text::Id::SettingsFullscreen),
                        &wantFullscreen)) {
      EventBus::instance().publish(SetFullscreenEvent{wantFullscreen});
    }
    ImGui::SetItemTooltip("%s", Text::cstr(Text::Id::SettingsFullscreenTip));
  }
#endif
  if (ImGui::Checkbox(Text::cstr(Text::Id::SettingsNameplates),
                      &settings.nameplates)) {
    if (arenaView) arenaView->setNameplates(settings.nameplates);
    settings.save(Settings::path());
  }
  ImGui::SetItemTooltip("%s", Text::cstr(Text::Id::SettingsNameplatesTip));
  if (ImGui::Checkbox(Text::cstr(Text::Id::SettingsReduceFlashes),
                      &settings.reduceFlashes)) {
    ImpactFrame::setCalm(settings.reduceFlashes);
    settings.save(Settings::path());
  }
  ImGui::SetItemTooltip("%s", Text::cstr(Text::Id::SettingsReduceFlashesTip));

  // Debug aid: the intro (title, tutorial) plays again next launch. Only the
  // tutorial flag in the player profile is cleared.
  {
    PlayerProfile::Store& profile = PlayerProfile::store();
    const bool nothingToReplay = !profile.get().tutorialCompleted;
    ImGui::BeginDisabled(nothingToReplay);
    if (ImGui::Button(Text::cstr(Text::Id::SettingsReplayIntro))) {
      profile.clearTutorialCompleted();
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("%s", Text::cstr(Text::Id::SettingsReplayIntroTip));
  }

#ifndef __EMSCRIPTEN__  // the browser build has no Direct
  // Direct: the host the lobby joins. Typed text goes to the field and not
  // to the game (the window withholds keys from the game while it is
  // active); saved when you leave the field, if it reads as an address.
  ImGui::SeparatorText(Text::cstr(Text::Id::SettingsDirect));
  if (!hostBufLoaded) {
    std::snprintf(hostBuf, sizeof(hostBuf), "%s", settings.hostAddress.c_str());
    hostBufLoaded = true;
    hostBad = false;
  }
  // A pad cannot type: the field shows the saved host, read only, and is
  // skipped by navigation, so a controller user moves straight past it.
  const bool padOnly = PadState::active;
  ImGui::TextUnformatted(Text::cstr(Text::Id::SettingsHost));
  ImGui::SetNextItemWidth(-1);
  if (padOnly) ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
  ImGui::InputTextWithHint(
      "##HostAddress", Text::cstr(Text::Id::SettingsHostHint), hostBuf,
      sizeof(hostBuf),
      padOnly ? ImGuiInputTextFlags_ReadOnly : ImGuiInputTextFlags_None);
  const bool hostEdited = ImGui::IsItemDeactivatedAfterEdit();
  if (padOnly) ImGui::PopItemFlag();
  ImGui::SetItemTooltip("%s", Text::cstr(Text::Id::SettingsHostTip));
  if (hostEdited && !padOnly) {
    const HostAddress::Parsed parsed = HostAddress::parse(hostBuf);
    if (parsed.ok || parsed.empty) {
      hostBad = false;
      settings.hostAddress = parsed.empty ? "" : HostAddress::trim(hostBuf);
      std::snprintf(hostBuf, sizeof(hostBuf), "%s",
                    settings.hostAddress.c_str());
      settings.save(Settings::path());
    } else {
      hostBad = true;  // keep what was saved; the line says why
    }
  }
  if (hostBad) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.6f, 0.5f, 1.0f));
    ImGui::TextWrapped("%s", Text::cstr(Text::Id::SettingsHostBad));
    ImGui::PopStyleColor();
  } else if (padOnly) {
    ImGui::TextDisabled("%s", Text::cstr(Text::Id::SettingsHostPad));
  }
#endif

  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();
  if (ImGui::Button(Text::cstr(Text::Id::SettingsDone), ImVec2(-1, 36)))
    open = false;

  ImGui::End();
  if (!open) showSettings = false;
}

void UISystem::renderHUD() {
  const Player& localPlayer = clientPrediction->getLocalPlayer();

  // HUD with portrait in top-left corner
  ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(280, 80), ImGuiCond_Always);

  ImGui::Begin("HUD", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground);

  // Get selected character portrait
  if (CharacterSelectionState::instance().hasSelection()) {
    uint32_t selectedId =
        CharacterSelectionState::instance().getSelectedCharacterId();
    const CharacterDefinition* character =
        CharacterRegistry::instance().getCharacter(selectedId);

    if (character) {
      // The face on the left (60x60)
      if (HeroArt::drawFace(ImGui::GetWindowDrawList(), character->name,
                            ImGui::GetCursorScreenPos(), 60.0f)) {
        ImGui::Dummy(ImVec2(60, 60));
        ImGui::SameLine();
      }
    }
  }

  // Health bar on the right
  ImGui::BeginGroup();
  ImGui::Text("Health");

  // Calculate health percentage
  float healthPercent = localPlayer.health / 100.0f;

  // Color based on health
  ImVec4 barColor;
  if (healthPercent > 0.6f) {
    barColor = ImVec4(0.0f, 1.0f, 0.0f, 1.0f);  // Green
  } else if (healthPercent > 0.3f) {
    barColor = ImVec4(1.0f, 1.0f, 0.0f, 1.0f);  // Yellow
  } else {
    barColor = ImVec4(1.0f, 0.0f, 0.0f, 1.0f);  // Red
  }

  ImGui::PushStyleColor(ImGuiCol_PlotHistogram, barColor);
  ImGui::ProgressBar(healthPercent, ImVec2(200, 0));
  ImGui::PopStyleColor();

  ImGui::EndGroup();

  ImGui::End();

  // Debug coordinate display (toggled with F1)
  if (showCoordinates) {
    ImGui::SetNextWindowPos(ImVec2(10, 100), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.8f);

    ImGui::Begin("Coordinates", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_AlwaysAutoResize);

    ImGui::SetWindowFontScale(1.5f);
    ImGui::TextColored(ImVec4(0.0f, 1.0f, 1.0f, 1.0f), "Position:");
    ImGui::Text("X: %.1f", localPlayer.x);
    ImGui::Text("Y: %.1f", localPlayer.y);
    ImGui::SetWindowFontScale(1.0f);

    ImGui::End();
  }

  renderMinimap();
}

void UISystem::renderPauseMenu() {
  // Semi-transparent black overlay
  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.5f));
  ImGui::Begin("Overlay", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs);
  ImGui::End();
  ImGui::PopStyleColor();

  // Centered pause menu
  ImVec2 center = ImGui::GetMainViewport()->GetCenter();
  ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  // Instance runs add Change hero and Restart run; the browser has no Quit.
  float pauseH = 250.0f;
#ifdef __EMSCRIPTEN__
  pauseH -= 50.0f;
#endif
  if (MatchDirector::instanceMode) pauseH += 96.0f;
  ImGui::SetNextWindowSize(ImVec2(300, pauseH), ImGuiCond_Always);

  ImGui::Begin((Text::get(Text::Id::PauseWindowTitle) + "###Paused").c_str(),
               nullptr,
               ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoCollapse);

  ImGui::TextUnformatted(Text::cstr(Text::Id::PauseHeading));
  ImGui::Separator();
  ImGui::Spacing();

  // Resume button (ESC)
  if (ImGui::Button(Text::cstr(Text::Id::PauseResume), ImVec2(-1, 40))) {
    GameStateManager::instance().transitionTo(GameState::Playing);
  }

  ImGui::Spacing();

  // Settings button
  if (ImGui::Button(Text::cstr(Text::Id::MenuSettings), ImVec2(-1, 40))) {
    showSettings = true;
  }

  ImGui::Spacing();

  // An instance run: change hero (give up this place, pick again) or start
  // the run over from the entrance (the host, for everyone).
  if (MatchDirector::instanceMode) {
    if (ImGui::Button(Text::cstr(Text::Id::PauseChangeHero), ImVec2(-1, 40))) {
      clientPrediction->sendToServer(serialize(AbandonMatchPacket()));
      CharacterSelectionState::instance().reset();
      clientPrediction->resetCharacterSelection();
      GameStateManager::instance().transitionTo(GameState::CharacterSelect);
    }
    ImGui::Spacing();
    const auto* arena = arenaView ? arenaView->arenaClient() : nullptr;
    const bool host =
        arena && arena->hasMatch() &&
        arena->match().hostId == clientPrediction->getLocalPlayerId();
    ImGui::BeginDisabled(!host);
    if (ImGui::Button(Text::cstr(Text::Id::PauseRestartRun), ImVec2(-1, 40))) {
      clientPrediction->sendToServer(serialize(RestartRunPacket()));
      GameStateManager::instance().transitionTo(GameState::Playing);
    }
    ImGui::EndDisabled();
    if (!host)
      ImGui::TextDisabled("%s", Text::cstr(Text::Id::PauseRestartHostOnly));
    ImGui::Spacing();
  }

  // Leave to the main menu. The match keeps running for the crew; this
  // client stops showing and playing it, and can Rejoin or Abandon there.
  if (ImGui::Button(Text::cstr(Text::Id::PauseLeave), ImVec2(-1, 40))) {
    if (MatchDirector::tutorialMode) {
      leaveTutorial();  // nobody is waiting: nothing to rejoin
    } else {
      awayCharacterId =
          CharacterSelectionState::instance().getSelectedCharacterId();
      CharacterSelectionState::instance().reset();
      clientPrediction->resetCharacterSelection();  // out of the fight
      GameStateManager::instance().transitionTo(
          awayCharacterId != 0 ? GameState::MainMenu
                               : GameState::CharacterSelect);
    }
  }

#ifndef __EMSCRIPTEN__
  ImGui::Spacing();

  // Quit button (not in the browser: see renderTitleScreen)
  if (ImGui::Button(Text::cstr(Text::Id::MenuQuit), ImVec2(-1, 40))) {
    Logger::info("Quit: the Quit button");
    window->close();
  }
#endif

  ImGui::End();
}

// Back to the menu from the lost-connection panel. The client keeps trying
// quietly, so a hero held for it is waiting when it picks one again.
void UISystem::reconnectToMenu() {
  reconnect->retry(steadyMs());
  // Home, as if just launched: no hero is remembered as "away".
  awayCharacterId = 0;
  GameStateManager::instance().transitionTo(GameState::MainMenu);
}

void UISystem::renderReconnectOverlay() {
  const bool gaveUp = reconnect->phase() == ClientReconnect::Phase::GaveUp;
  const int64_t now = steadyMs();
  const bool pad = PadState::active;

  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.55f));
  ImGui::Begin("ReconnectDim", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs);
  ImGui::End();
  ImGui::PopStyleColor();

  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(380, gaveUp ? 180.0f : 135.0f),
                           ImGuiCond_Always);
  ImGui::Begin("###Reconnect", nullptr,
               ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
                   ImGuiWindowFlags_NoNav);
  ImGui::TextUnformatted(Text::cstr(Text::Id::ReconnectTitle));
  ImGui::Separator();
  ImGui::Spacing();
  if (!gaveUp) {
    ImGui::TextUnformatted(
        Text::fmt(Text::Id::ReconnectTrying,
                  {{"n", std::to_string(reconnect->attempt())},
                   {"max", std::to_string(reconnect->maxAttempts())}})
            .c_str());
    const int64_t wait = reconnect->msUntilNext(now);
    ImGui::TextDisabled(
        "%s",
        (wait > 0
             ? Text::fmt(Text::Id::ReconnectNext,
                         {{"seconds", std::to_string((wait + 999) / 1000)}})
             : Text::get(Text::Id::ReconnectNow))
            .c_str());
    ImGui::Spacing();
    ImGui::TextWrapped("%s", Text::cstr(Text::Id::ReconnectKept));
    ImGui::End();
    return;
  }

  ImGui::TextUnformatted(Text::cstr(Text::Id::ReconnectGaveUp));
  ImGui::Spacing();
  // The choices: Enter / A and Esc / B. The first is the one in hand
  // (lit), so it is plain which button the confirm key presses.
  bool retry = ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
               ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false) ||
               PadState::reconnectChoice == 1;
  bool menu = PadState::reconnectChoice == 2;
  PadState::reconnectChoice = 0;
  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.45f, 0.75f, 1.0f));
  ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 2.0f);
  if (ImGui::Button(
          Text::fmt(Text::Id::ReconnectRetry, {{"key", pad ? "A" : "Enter"}})
              .c_str(),
          ImVec2(-1, 40))) {
    retry = true;
  }
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(2);
  ImGui::Spacing();
  if (ImGui::Button(
          Text::fmt(Text::Id::ReconnectMenu, {{"key", pad ? "B" : "Esc"}})
              .c_str(),
          ImVec2(-1, 40))) {
    menu = true;
  }
  ImGui::End();
  if (retry) {
    reconnect->retry(now);
  } else if (menu) {
    reconnectToMenu();
  }
}

void UISystem::renderDeathScreen() {
  // Dark red overlay (darker and more dramatic than pause)
  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.2f, 0.0f, 0.0f, 0.7f));

  ImGui::Begin("DeathOverlay", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs);
  ImGui::End();
  ImGui::PopStyleColor();

  // Centered death message
  ImVec2 center = ImGui::GetMainViewport()->GetCenter();
  ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowBgAlpha(0.0f);

  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));

  ImGui::Begin("DeathMessage", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize);

  // Calculate respawn time remaining
  const Player& localPlayer = clientPrediction->getLocalPlayer();
  float deathDuration = currentTime - localPlayer.deathTime / 1000.0f;
  float respawnDelay = Config::Gameplay::PLAYER_RESPAWN_DELAY / 1000.0f;
  float timeRemaining = std::max(0.0f, respawnDelay - deathDuration);

  // Pulsing "YOU DIED" text in red
  float pulseAlpha = 0.7f + 0.3f * sinf(currentTime * 4.0f);
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.2f, 0.2f, pulseAlpha));

  // Large font for dramatic effect
  ImGui::SetWindowFontScale(3.0f);
  ImGui::Text("YOU DIED");
  ImGui::SetWindowFontScale(1.0f);

  ImGui::PopStyleColor();
  ImGui::PopStyleVar();

  ImGui::Spacing();
  ImGui::Spacing();

  // Respawn countdown in white
  if (timeRemaining > 0.0f) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 0.9f));
    ImGui::Text("Respawning in %.1f...", timeRemaining);
    ImGui::PopStyleColor();
  } else {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.5f, 1.0f, 0.5f, 0.9f));
    ImGui::Text("Respawning...");
    ImGui::PopStyleColor();
  }

  ImGui::End();
}

// In the arena the only items are infusions (issue #41), so I is a quick
// look at the pack over the live HUD, and B (or its button) opens the suit
// to install them. The legacy screen below is for the non-arena client.
void UISystem::renderArenaInventory() {
  // Opening I swaps the B suit screen for the quick view.
  if (lastRenderedState != GameState::Inventory) {
    arenaView->closeSuitScreen();
  }
  arenaView->render();
  // The suit is showing (B pressed, or intermission at the ship, where the
  // suit is the phase itself and already holds the pack): let it own the
  // screen instead of drawing the quick view on top of it.
  if (arenaView->suitScreenShowing()) {
    GameStateManager::instance().transitionTo(GameState::Playing);
    return;
  }
  if (arenaView->drawPackScreen()) {
    arenaView->openSuitScreen();
    GameStateManager::instance().transitionTo(GameState::Playing);
  }
}

void UISystem::renderInventory() {
  const Player& localPlayer = clientPrediction->getLocalPlayer();
  const ItemRegistry& registry = ItemRegistry::instance();

  // Fullscreen inventory window
  ImVec2 center = ImGui::GetMainViewport()->GetCenter();
  ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(800, 600), ImGuiCond_Always);

  ImGui::Begin("Inventory (Press I to close)", nullptr,
               ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoCollapse);

  // Layout: Left side = inventory grid, Right side = equipment + stats
  ImGui::Columns(2, "InventoryColumns", true);
  ImGui::SetColumnWidth(0, 550);

  // === LEFT COLUMN: Inventory Grid ===
  ImGui::Text("Inventory (20 slots)");
  ImGui::Separator();
  ImGui::Spacing();

  const float slotSize = 100.0f;
  const int columns = 5;
  const int rows = 4;

  for (int row = 0; row < rows; row++) {
    for (int col = 0; col < columns; col++) {
      int slotIndex = row * columns + col;
      const ItemStack& stack = localPlayer.inventory[slotIndex];

      if (col > 0) {
        ImGui::SameLine();
      }

      ImGui::PushID(slotIndex);

      // Draw slot button
      if (stack.isEmpty()) {
        ImGui::Button("Empty", ImVec2(slotSize, slotSize));
      } else {
        const ItemDefinition* item = registry.getItem(stack.itemId);
        if (item) {
          std::string label =
              item->name + "\nx" + std::to_string(stack.quantity);
          bool clicked =
              ImGui::Button(label.c_str(), ImVec2(slotSize, slotSize));

          // Handle click-to-equip
          if (clicked) {
            handleInventorySlotClick(slotIndex, *item);
          }

          // Handle double-click-to-use for consumables
          if (item->type == ItemType::Consumable && ImGui::IsItemHovered() &&
              ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            handleConsumableUse(slotIndex, *item);
          }

          // Tooltip on hover
          if (ImGui::IsItemHovered()) {
            ImGui::SetNextWindowSize(ImVec2(300, 0), ImGuiCond_Always);
            ImGui::BeginTooltip();
            ImGui::Text("%s", item->name.c_str());

            // Rarity color
            const char* rarityName = "Common";
            ImVec4 rarityColor = ImVec4(0.8f, 0.8f, 0.8f, 1.0f);
            switch (item->rarity) {
              case ItemRarity::Uncommon:
                rarityName = "Uncommon";
                rarityColor = ImVec4(0.0f, 1.0f, 0.0f, 1.0f);
                break;
              case ItemRarity::Rare:
                rarityName = "Rare";
                rarityColor = ImVec4(0.0f, 0.5f, 1.0f, 1.0f);
                break;
              case ItemRarity::Epic:
                rarityName = "Epic";
                rarityColor = ImVec4(0.6f, 0.0f, 1.0f, 1.0f);
                break;
              case ItemRarity::Legendary:
                rarityName = "Legendary";
                rarityColor = ImVec4(1.0f, 0.5f, 0.0f, 1.0f);
                break;
              default:
                break;
            }
            ImGui::TextColored(rarityColor, "%s", rarityName);

            ImGui::Separator();
            ImGui::TextWrapped("%s", item->description.c_str());

            // Stats
            if (item->damage > 0) {
              ImGui::Text("Damage: +%d", item->damage);
            }
            if (item->armor > 0) {
              ImGui::Text("Armor: +%d", item->armor);
            }
            if (item->healthBonus > 0) {
              ImGui::Text("Health: +%d", item->healthBonus);
            }
            if (item->healAmount > 0) {
              ImGui::Text("Heals: %d HP", item->healAmount);
            }

            ImGui::EndTooltip();
          }
        } else {
          ImGui::Button("Unknown", ImVec2(slotSize, slotSize));
        }
      }

      ImGui::PopID();
    }
  }

  // === RIGHT COLUMN: Equipment + Stats ===
  ImGui::NextColumn();

  ImGui::Text("Equipment");
  ImGui::Separator();
  ImGui::Spacing();

  // Weapon slot
  ImGui::Text("Weapon:");
  const ItemStack& weaponSlot = localPlayer.equipment[EQUIPMENT_WEAPON_SLOT];
  if (weaponSlot.isEmpty()) {
    ImGui::Button("No Weapon", ImVec2(200, 80));
  } else {
    const ItemDefinition* weapon = registry.getItem(weaponSlot.itemId);
    if (weapon) {
      bool clicked = ImGui::Button(weapon->name.c_str(), ImVec2(200, 80));
      if (clicked) {
        handleEquipmentSlotClick(EQUIPMENT_WEAPON_SLOT);
      }
      if (ImGui::IsItemHovered()) {
        ImGui::SetNextWindowSize(ImVec2(250, 0), ImGuiCond_Always);
        ImGui::BeginTooltip();
        ImGui::Text("%s", weapon->name.c_str());
        ImGui::Text("Damage: +%d", weapon->damage);
        ImGui::EndTooltip();
      }
    }
  }

  ImGui::Spacing();

  // Armor slot
  ImGui::Text("Armor:");
  const ItemStack& armorSlot = localPlayer.equipment[EQUIPMENT_ARMOR_SLOT];
  if (armorSlot.isEmpty()) {
    ImGui::Button("No Armor", ImVec2(200, 80));
  } else {
    const ItemDefinition* armor = registry.getItem(armorSlot.itemId);
    if (armor) {
      bool clicked = ImGui::Button(armor->name.c_str(), ImVec2(200, 80));
      if (clicked) {
        handleEquipmentSlotClick(EQUIPMENT_ARMOR_SLOT);
      }
      if (ImGui::IsItemHovered()) {
        ImGui::SetNextWindowSize(ImVec2(250, 0), ImGuiCond_Always);
        ImGui::BeginTooltip();
        ImGui::Text("%s", armor->name.c_str());
        ImGui::Text("Armor: +%d", armor->armor);
        ImGui::Text("Health: +%d", armor->healthBonus);
        ImGui::EndTooltip();
      }
    }
  }

  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();

  // Stats display
  ImGui::Text("Stats");
  ImGui::Separator();

  // Calculate total stats with equipment bonuses
  int totalDamage = 0;
  int totalArmor = 0;
  int totalHealthBonus = 0;

  if (!weaponSlot.isEmpty()) {
    const ItemDefinition* weapon = registry.getItem(weaponSlot.itemId);
    if (weapon) {
      totalDamage += weapon->damage;
    }
  }

  if (!armorSlot.isEmpty()) {
    const ItemDefinition* armor = registry.getItem(armorSlot.itemId);
    if (armor) {
      totalArmor += armor->armor;
      totalHealthBonus += armor->healthBonus;
    }
  }

  ImGui::Text("Damage: %d", totalDamage);
  ImGui::Text("Armor: %d", totalArmor);
  ImGui::Text("Max Health: %.0f (+%d)", localPlayer.health, totalHealthBonus);

  ImGui::Columns(1);

  ImGui::End();
}

// UI interaction handlers

void UISystem::handleInventorySlotClick(int slotIndex,
                                        const ItemDefinition& item) {
  uint8_t equipmentSlot = 255;

  if (item.type == ItemType::Weapon) {
    equipmentSlot = EQUIPMENT_WEAPON_SLOT;
  } else if (item.type == ItemType::Armor) {
    equipmentSlot = EQUIPMENT_ARMOR_SLOT;
  } else if (item.type == ItemType::Consumable) {
    Logger::info("Double-click consumable items to use them");
    return;
  }

  EquipItemPacket packet;
  packet.inventorySlot = static_cast<uint8_t>(slotIndex);
  packet.equipmentSlot = equipmentSlot;

  client->send(serialize(packet));

  Logger::info("Equipping " + item.name);
}

void UISystem::handleEquipmentSlotClick(int equipmentSlotIndex) {
  const Player& localPlayer = clientPrediction->getLocalPlayer();
  const ItemStack& equipSlot = localPlayer.equipment[equipmentSlotIndex];

  if (equipSlot.isEmpty()) {
    return;
  }

  int emptySlot = localPlayer.findEmptySlot();
  if (emptySlot == -1) {
    Logger::info("Inventory full, cannot unequip item");
    return;
  }

  EquipItemPacket packet;
  packet.inventorySlot = static_cast<uint8_t>(equipmentSlotIndex);
  packet.equipmentSlot = 255;  // Unequip mode

  client->send(serialize(packet));

  const ItemRegistry& registry = ItemRegistry::instance();
  const ItemDefinition* item = registry.getItem(equipSlot.itemId);
  if (item) {
    Logger::info("Unequipping " + item->name);
  }
}

void UISystem::handleConsumableUse(int slotIndex, const ItemDefinition& item) {
  // Check if healing item and already at max health
  const Player& localPlayer = clientPrediction->getLocalPlayer();
  if (item.healAmount > 0 && localPlayer.health >= Config::Player::MAX_HEALTH) {
    // Show notification that you're already at full health
    Notification notification;
    notification.message = "Already at full health!";
    notification.timestamp = currentTime;
    notifications.push_back(notification);

    Logger::info("Cannot use " + item.name + " - already at full health");
    return;
  }

  UseItemPacket packet;
  packet.slotIndex = static_cast<uint8_t>(slotIndex);

  client->send(serialize(packet));

  Logger::info("Using " + item.name);
}

void UISystem::onItemPickedUp(const ItemPickedUpEvent& e) {
  const ItemRegistry& registry = ItemRegistry::instance();
  const ItemDefinition* item = registry.getItem(e.itemId);

  if (item) {
    std::string message = "+ " + item->name;
    if (e.quantity > 1) {
      message += " x" + std::to_string(e.quantity);
    }

    Notification notification;
    notification.message = message;
    notification.timestamp = currentTime;
    notifications.push_back(notification);

    // Keep only last 5 notifications
    while (notifications.size() > 5) {
      notifications.pop_front();
    }
  }
}

void UISystem::renderNotifications() {
  if (notifications.empty()) {
    return;
  }

  // Render notifications in bottom-right corner
  ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x - 10,
                                 ImGui::GetIO().DisplaySize.y - 10),
                          ImGuiCond_Always, ImVec2(1.0f, 1.0f));
  ImGui::SetNextWindowBgAlpha(0.7f);

  ImGui::Begin("Notifications", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                   ImGuiWindowFlags_NoInputs |
                   ImGuiWindowFlags_AlwaysAutoResize);

  // Render notifications from oldest to newest
  for (const auto& notification : notifications) {
    float age = currentTime - notification.timestamp;
    float alpha = 1.0f;

    // Fade out in last 0.5 seconds
    if (age > 2.5f) {
      alpha = 1.0f - ((age - 2.5f) / 0.5f);
    }

    ImGui::TextColored(ImVec4(1.0f, 1.0f, 0.6f, alpha), "%s",
                       notification.message.c_str());
  }

  ImGui::End();
}

void UISystem::renderEffectBars() {
  if (!effectTracker) {
    return;
  }

  // Get nearby enemies from enemy interpolation
  // For now, just show effects in top-right corner for all enemies with effects
  ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x - 210, 10),
                          ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(200, 0), ImGuiCond_Always);

  ImGui::Begin("Active Effects", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize);

  ImGui::Text("Enemy Effects:");
  ImGui::Separator();

  // For now, we'll iterate over all possible enemy IDs (1-100)
  // In a real implementation, you'd get the list from EnemyInterpolation
  bool foundAny = false;
  for (uint32_t enemyId = 1; enemyId < 100; ++enemyId) {
    const auto& effects = effectTracker->getEffects(enemyId, true);
    if (effects.empty()) {
      continue;
    }

    foundAny = true;
    ImGui::Text("Enemy %u:", enemyId);
    ImGui::Indent();

    for (const auto& effect : effects) {
      const EffectDefinition& def = EffectRegistry::get(effect.type);

      // Color based on effect category
      ImVec4 color;
      if (def.category == EffectCategory::Buff) {
        color = ImVec4(0.2f, 0.8f, 0.2f, 1.0f);  // Green for buffs
      } else if (def.category == EffectCategory::Debuff) {
        color = ImVec4(0.8f, 0.2f, 0.2f, 1.0f);  // Red for debuffs
      } else {
        color = ImVec4(0.7f, 0.7f, 0.2f, 1.0f);  // Yellow for neutral
      }

      // Create colored box with effect name and stacks
      ImGui::PushStyleColor(ImGuiCol_Button, color);
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, color);
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, color);

      char label[64];
      if (effect.stacks > 1) {
        snprintf(label, sizeof(label), "%s x%d", def.name, effect.stacks);
      } else {
        snprintf(label, sizeof(label), "%s", def.name);
      }

      ImGui::Button(label, ImVec2(180, 22));
      ImGui::PopStyleColor(3);

      // Show duration on same line
      ImGui::SameLine();
      float durationSec = effect.remainingDuration / 1000.0f;
      ImGui::Text("%.1fs", durationSec);
    }

    ImGui::Unindent();
    ImGui::Spacing();
  }

  if (!foundAny) {
    ImGui::TextDisabled("No active effects");
  }

  ImGui::End();
}

void UISystem::onObjectiveUpdated(const ObjectiveUpdatedEvent& e) {
  // Check if we already have a notification for this objective
  for (auto& notification : objectiveNotifications) {
    if (notification.objectiveId == e.objectiveId) {
      // Update existing notification
      notification.state = e.state;
      notification.progress = e.progress;
      notification.name = e.name;
      notification.timestamp = currentTime;
      return;
    }
  }

  // Create new notification
  ObjectiveNotification notification;
  notification.objectiveId = e.objectiveId;
  notification.name = e.name;
  notification.state = e.state;
  notification.progress = e.progress;
  notification.timestamp = currentTime;
  objectiveNotifications.push_back(notification);

  // Keep only last 5 objective notifications
  while (objectiveNotifications.size() > 5) {
    objectiveNotifications.pop_front();
  }

  Logger::info("Objective updated: " + e.name +
               " - State: " + std::to_string(e.state) +
               " Progress: " + std::to_string(e.progress));
}

void UISystem::renderObjectiveActivity() {
  if (objectiveNotifications.empty()) {
    return;
  }

  // Render objective notifications in top-left corner below HUD
  ImGui::SetNextWindowPos(ImVec2(10, 100), ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.8f);

  ImGui::Begin("Objectives", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                   ImGuiWindowFlags_AlwaysAutoResize);

  for (const auto& notification : objectiveNotifications) {
    float age = currentTime - notification.timestamp;
    float alpha = 1.0f;

    // Fade out in last 1 second
    if (age > 4.0f) {
      alpha = 1.0f - ((age - 4.0f) / 1.0f);
    }

    // Color based on state: Yellow=Inactive, Blue=InProgress,
    // Orange=ReadyToDeposit, Green=Completed
    ImVec4 color;
    const char* stateText;
    switch (notification.state) {
      case 0:                                     // Inactive
        color = ImVec4(1.0f, 1.0f, 0.2f, alpha);  // Yellow
        stateText = "Available";
        break;
      case 1:                                     // InProgress
        color = ImVec4(0.2f, 0.6f, 1.0f, alpha);  // Blue
        stateText = "In Progress";
        break;
      case 2:                                     // ReadyToDeposit
        color = ImVec4(1.0f, 0.6f, 0.0f, alpha);  // Orange
        stateText = "Return to deposit point";
        break;
      case 3:                                     // Completed
        color = ImVec4(0.2f, 1.0f, 0.2f, alpha);  // Green
        stateText = "Completed!";
        break;
      default:
        color = ImVec4(0.8f, 0.8f, 0.8f, alpha);  // Gray
        stateText = "Unknown";
        break;
    }

    ImGui::TextColored(color, "%s", notification.name.c_str());
    ImGui::SameLine();
    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, alpha), "- %s", stateText);

    // Show progress bar for in-progress objectives
    if (notification.state == 1) {  // InProgress
      ImGui::PushStyleColor(ImGuiCol_PlotHistogram,
                            ImVec4(0.2f, 0.6f, 1.0f, alpha));
      ImGui::ProgressBar(notification.progress, ImVec2(200, 0));
      ImGui::PopStyleColor();
    } else if (notification.state == 2) {  // ReadyToDeposit
      ImGui::PushStyleColor(ImGuiCol_PlotHistogram,
                            ImVec4(1.0f, 0.6f, 0.0f, alpha));
      ImGui::ProgressBar(1.0f, ImVec2(200, 0), "Carry to deposit");
      ImGui::PopStyleColor();
    }
  }

  ImGui::End();
}

void UISystem::openOnDirect(const std::string& note) {
  choosePlay(CampHome::Choice::Direct, true);
  homeLine = note;
}

bool UISystem::closeTopOverlay(GameState state) {
  // Esc on the lost-connection panel: back to the menu once it gave up (it
  // never opens the pause menu behind it).
  if (reconnectShown) {
    if (reconnect->phase() == ClientReconnect::Phase::GaveUp) {
      reconnectToMenu();
    }
    return true;
  }
#ifndef __EMSCRIPTEN__
  if (state == GameState::MainMenu) {
    if (passwordPrompt) {  // Esc / B: no password after all
      closePasswordPrompt();
      homeFocus = CampMenu::Item::Play;
      return true;
    }
    if (directJoin.trying()) {  // Esc / B: stop reaching
      directJoin.cancel();
      PasswordAuth::wipe(directPassword);
      homeFocus = CampMenu::Item::Play;  // Cancel had it
      return true;
    }
  }
#endif
  if (showHeroes) {
    showHeroes = false;
    if (pick) pick->takeFocus = true;
    return true;
  }
  if (pick && state == GameState::MainMenu) {
    if (CampPick::back(*pick)) {
      pick.reset();
      homeFocus = CampMenu::Item::ChangeHero;
    }
    return true;
  }
  if (showSettings) {
    showSettings = false;
    return true;
  }
  // The suit screen only shows while playing; under the pause menu the
  // pause menu is on top, so Esc resumes first.
  if (state == GameState::Playing && arenaView) {
    return arenaView->closeSuitScreen();
  }
  return false;
}

void UISystem::onKeyDown(const KeyDownEvent& e) {
  GameState currentState = GameStateManager::instance().getCurrentState();

  // F3: the look techniques panel (any screen)
  if (e.key == SDLK_F3) {
    LiveHeroes::panelOpen() = !LiveHeroes::panelOpen();
    return;
  }

  // F1: Toggle coordinate display (during gameplay)
  if (e.key == SDLK_F1 && (currentState == GameState::Playing ||
                           currentState == GameState::Paused)) {
    showCoordinates = !showCoordinates;
    Logger::info("Coordinate display: " +
                 std::string(showCoordinates ? "ON" : "OFF"));
    return;
  }

  // Only handle keyboard navigation in CharacterSelect state
  if (currentState != GameState::CharacterSelect) {
    return;
  }
  if (lastRenderedState != GameState::CharacterSelect) {
    return;  // this key press is what brought us here
  }
  // Locked in to a co-op lobby: Change hero first.
  if (coopSelect && CharacterSelectionState::instance().hasSelection()) {
    return;
  }

  const auto& rows = characterRows();
  int rowIndex = 0;
  int rowStart = 0;
  keyboardFocusedIndex = std::max(0, keyboardFocusedIndex);
  while (rowIndex + 1 < static_cast<int>(rows.size()) &&
         keyboardFocusedIndex >=
             rowStart + static_cast<int>(rows[rowIndex].characters.size())) {
    rowStart += rows[rowIndex++].characters.size();
  }
  const int rowSize = static_cast<int>(rows[rowIndex].characters.size());
  const int col = keyboardFocusedIndex - rowStart;
  const auto* arena = arenaView ? arenaView->arenaClient() : nullptr;

  switch (e.key) {
    case SDLK_LEFT:
      if (keyboardFocusedIndex > 0) --keyboardFocusedIndex;
      break;
    case SDLK_RIGHT:
      if (col + 1 < rowSize || rowIndex + 1 < static_cast<int>(rows.size())) {
        ++keyboardFocusedIndex;
      }
      break;
    case SDLK_UP:
      if (rowIndex > 0) {
        const int size = static_cast<int>(rows[rowIndex - 1].characters.size());
        keyboardFocusedIndex = rowStart - size + std::min(col, size - 1);
      }
      break;
    case SDLK_DOWN:
      if (rowIndex + 1 < static_cast<int>(rows.size())) {
        const int size = static_cast<int>(rows[rowIndex + 1].characters.size());
        keyboardFocusedIndex = rowStart + rowSize + std::min(col, size - 1);
      }
      break;
    case SDLK_SPACE:
    case SDLK_RETURN: {
      const uint32_t id = e.key == SDLK_RETURN && selectedCharacterId != 0
                              ? selectedCharacterId
                              : rows[rowIndex].characters[col]->id;
      const auto* kit = Arena::kitInfo(id);
      if (!kit || !Arena::isOnRoster(id) || padLockedOut(id) ||
          roleTaken(arena, clientPrediction->getLocalPlayerId(),
                    Arena::crewRole(*kit)))
        break;
      selectedCharacterId = id;
      if (e.key == SDLK_RETURN) {
        CharacterSelectionState::instance().setSelectedCharacter(id);
        // In a co-op lobby, Enter locks in; the host's Start takes you in.
        if (!coopSelect) {
          GameStateManager::instance().transitionTo(GameState::Playing);
        }
      }
      break;
    }
    default:
      break;
  }
}

void UISystem::renderMinimap() {
  if (!camera || !clientPrediction) return;

  static constexpr float MAP_W = 200.0f;
  static constexpr float MAP_H = 150.0f;
  static constexpr float PADDING = 10.0f;
  const float screenW = static_cast<float>(Config::Screen::WIDTH);
  const float screenH = static_cast<float>(Config::Screen::HEIGHT);

  ImGui::SetNextWindowPos(
      ImVec2(screenW - MAP_W - PADDING, screenH - MAP_H - PADDING),
      ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(MAP_W, MAP_H), ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.6f);
  ImGui::Begin("Minimap", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs |
                   ImGuiWindowFlags_NoScrollbar);

  ImDrawList* draw = ImGui::GetWindowDrawList();
  const ImVec2 origin = ImGui::GetWindowPos();

  // World bounds (world coords span [-worldWidth/2, worldWidth/2])
  const float halfWorldW = camera->worldWidth / 2.0f;
  const float halfWorldH = camera->worldHeight / 2.0f;

  // Convert a world position to minimap pixel position
  auto worldToMinimap = [&](float wx, float wy) -> ImVec2 {
    float nx = (wx + halfWorldW) / camera->worldWidth;   // 0..1
    float ny = (wy + halfWorldH) / camera->worldHeight;  // 0..1
    return ImVec2(origin.x + nx * MAP_W, origin.y + ny * MAP_H);
  };

  // Draw border
  draw->AddRect(origin, ImVec2(origin.x + MAP_W, origin.y + MAP_H),
                IM_COL32(200, 200, 200, 200), 0.0f, 0, 1.5f);

  // Draw objectives
  const auto& objectives = clientPrediction->getObjectives();
  for (const auto& [id, obj] : objectives) {
    ImVec2 pos = worldToMinimap(obj.x, obj.y);
    // Scale objective radius to minimap space
    float radiusX = obj.radius / camera->worldWidth * MAP_W;
    float radiusY = obj.radius / camera->worldHeight * MAP_H;
    float displayRadius = (radiusX + radiusY) * 0.5f;
    displayRadius = std::max(3.0f, std::min(displayRadius, 20.0f));

    ImU32 color;
    switch (static_cast<int>(obj.state)) {
      case 0:  // Inactive
        color = IM_COL32(180, 180, 60, 200);
        break;
      case 1:  // InProgress
        color = IM_COL32(60, 120, 255, 220);
        break;
      case 2:  // ReadyToDeposit
        color = IM_COL32(255, 140, 0, 220);
        break;
      case 3:  // Completed
        color = IM_COL32(60, 220, 60, 200);
        break;
      default:
        color = IM_COL32(180, 180, 180, 180);
        break;
    }
    draw->AddCircle(pos, displayRadius, color, 0, 1.5f);
    // Small filled center dot
    draw->AddCircleFilled(pos, 2.0f, color);

    // Draw deposit point as a diamond marker if present
    if (obj.state != ObjectiveState::Completed) {
      ImVec2 dp = worldToMinimap(obj.depositX, obj.depositY);
      constexpr float D = 5.0f;
      ImU32 depositColor = IM_COL32(255, 200, 50, 230);
      draw->AddQuadFilled(ImVec2(dp.x, dp.y - D), ImVec2(dp.x + D, dp.y),
                          ImVec2(dp.x, dp.y + D), ImVec2(dp.x - D, dp.y),
                          depositColor);
      draw->AddQuad(ImVec2(dp.x, dp.y - D), ImVec2(dp.x + D, dp.y),
                    ImVec2(dp.x, dp.y + D), ImVec2(dp.x - D, dp.y),
                    IM_COL32(255, 255, 255, 180), 1.0f);
    }
  }

  // Draw enemies (red dots)
  if (enemyInterpolation) {
    const auto& enemyIds = enemyInterpolation->getEnemyIds();
    for (uint32_t eid : enemyIds) {
      Enemy enemy;
      if (enemyInterpolation->getInterpolatedState(eid, 0.0f, enemy)) {
        ImVec2 pos = worldToMinimap(enemy.x, enemy.y);
        draw->AddCircleFilled(pos, 3.0f, IM_COL32(220, 60, 60, 230));
      }
    }
  }

  // Draw remote players (team color dots)
  if (remoteInterpolation) {
    const auto& remoteIds = remoteInterpolation->getRemotePlayerIds();
    for (uint32_t pid : remoteIds) {
      Player remote;
      if (remoteInterpolation->getInterpolatedState(pid, 0.0f, remote)) {
        ImVec2 pos = worldToMinimap(remote.x, remote.y);
        ImU32 col = IM_COL32(remote.r, remote.g, remote.b, 230);
        draw->AddCircleFilled(pos, 4.0f, col);
        draw->AddCircle(pos, 4.0f, IM_COL32(255, 255, 255, 150), 0, 1.0f);
      }
    }
  }

  // Draw ship (home base) as a blue cross
  if (clientPrediction->hasShipLocation()) {
    ImVec2 sp = worldToMinimap(clientPrediction->getShipX(),
                               clientPrediction->getShipY());
    constexpr float ARM = 6.0f;
    constexpr float THICK = 2.0f;
    ImU32 shipColor = IM_COL32(80, 160, 255, 240);
    // Horizontal bar
    draw->AddRectFilled(ImVec2(sp.x - ARM, sp.y - THICK),
                        ImVec2(sp.x + ARM, sp.y + THICK), shipColor);
    // Vertical bar
    draw->AddRectFilled(ImVec2(sp.x - THICK, sp.y - ARM),
                        ImVec2(sp.x + THICK, sp.y + ARM), shipColor);
  }

  // Draw local player (bright white, slightly larger)
  {
    const Player& local = clientPrediction->getLocalPlayer();
    ImVec2 pos = worldToMinimap(local.x, local.y);
    draw->AddCircleFilled(pos, 5.0f, IM_COL32(255, 255, 255, 255));
    draw->AddCircle(pos, 5.0f, IM_COL32(80, 80, 80, 200), 0, 1.0f);
  }

  ImGui::End();
}

void UISystem::setArenaView(ArenaView* view) {
  arenaView = view;
  HeroTutorial::onLeave([this] { leaveTutorial(); });
  ImpactFrame::setCalm(settings.reduceFlashes);
  if (arenaView) arenaView->setNameplates(settings.nameplates);
}
