#include <bitset>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <unordered_map>

#include "AdminMode.h"
#include "AnimationAssetLoader.h"
#include "AnimationSystem.h"
#include "ArenaClient.h"
#include "ArenaView.h"
#include "Camera.h"
#include "CameraMomentClient.h"
#include "CampHome.h"
#include "CharacterRegistry.h"
#include "CharacterSelectionState.h"
#include "ClientPrediction.h"
#include "ClientReconnect.h"
#include "CollisionDebugRenderer.h"
#include "CollisionSystem.h"
#include "CombatSystem.h"
#include "DamageNumberSystem.h"
#include "EffectTracker.h"
#include "EnemyInterpolation.h"
#include "EnemySystem.h"
#include "EventBus.h"
#include "GameLoop.h"
#include "GameSession.h"
#include "GameStateManager.h"
#include "HeroTutorial.h"
#include "HomeScreen.h"
#include "HostAddress.h"
#include "InputSystem.h"
#include "ItemRegistry.h"
#include "LiveHero.h"
#include "Logger.h"
#include "LookLab.h"
#include "LookStudy.h"
#include "MapSelectionState.h"
#include "MatchDirector.h"
#include "MeterLayout.h"
#include "MilesTerminalUi.h"
#include "MusicSystem.h"
#include "MusicZoneDebugRenderer.h"
#include "NetworkClient.h"
#include "NetworkProtocol.h"
#include "Objective.h"
#include "ObjectiveDebugRenderer.h"
#include "PlayerProfile.h"
#include "PromptsClient.h"
#include "RemotePlayerInterpolation.h"
#include "RenderSystem.h"
#include "RunEndingClient.h"
#include "RunRecapStore.h"
#include "ServerGameState.h"
#include "Settings.h"
#include "SfxSystem.h"
#include "TestInputReader.h"
#include "Text.h"
#include "TextureManager.h"
#include "TileRenderer.h"
#include "TiledMap.h"
#include "TitleScreen.h"
#include "UISystem.h"
#include "Window.h"
#include "WorldConfig.h"
#include "config/NetworkConfig.h"
#include "config/ScreenConfig.h"
#include "config/TestMode.h"
#include "config/TimingConfig.h"
#include "imgui.h"
#include "transport/ENetTransport.h"
#include "transport/InMemoryTransport.h"
#include "transport/PasswordAuth.h"

namespace {

// Where this client keeps the server's rejoin token between launches: a
// client that crashed or lost its connection is relaunched and walks back
// into the hero it left (ServerGameState holds the hero for five minutes).
// Each couch slot keeps its own, so two windows on one machine don't swap.
std::string rejoinTokenPath(int couchSlot) {
  if (const char *forced = std::getenv("GAMBIT_REJOIN_TOKEN_FILE")) {
    return forced;
  }
  const char *home = std::getenv("HOME");
  const std::string dir = std::string(home ? home : ".") + "/.gambit";
  const std::string slot =
      couchSlot >= 0 ? "_slot" + std::to_string(couchSlot) : "";
  return dir + "/rejoin_token" + slot;
}

uint64_t loadRejoinToken(const std::string &path) {
  std::ifstream in(path);
  std::string hex;
  if (!(in >> hex) || hex.empty() || hex.size() > 16) {
    return 0;
  }
  return std::strtoull(hex.c_str(), nullptr, 16);
}

void saveRejoinToken(const std::string &path, uint64_t token) {
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(path).parent_path(),
                                      ec);
  std::ofstream out(path, std::ios::trunc);
  char hex[17];
  std::snprintf(hex, sizeof(hex), "%016llx",
                static_cast<unsigned long long>(token));
  out << hex << "\n";
}

} // namespace

int main(int argc, char *argv[]) {
  Logger::init();

  // Pick the text language before anything reads text (include/Text.h).
  {
    Settings saved;
    saved.load(Settings::path());
    Text::setLocale(saved.language);
  }

  // Parse command line arguments
  //   --admin             admin mode: start a hosted run with 1 to 3 humans
  //                       (the same as admin=true in settings.ini)
  //   --embedded          run the server inside this process (solo play)
  //   --pack-trial        with --embedded: rounds are Mythic+ pack trials
  //   --connect <host>    server address, "host" or "host:port" (default
  //                       127.0.0.1). Exits if nobody answers.
  //   --direct <host>     the same, for the client Direct (lobby) starts once
  //                       the host in Settings has answered: if the host has
  //                       gone since, start on the home screen's lobby with
  //                       a note instead of exiting
  //   --map <path.tmx>    map to load (must match the server's map)
  //   --test-mode         scripted input + screenshots (see visual-test skill)
  //   --moment <name> [s] with --embedded: play that camera moment once, s
  //                       seconds (default 8) into the first fight (debug)
  //   --record <n>        with --test-mode: save every nth frame for clips
  //   --controller <n>    game controller for this client: 0 = first
  //                       (default), 1 = second, ... or "none". Passing it
  //                       also keeps the controller working while the
  //                       window is in the background (couch co-op).
  //   --window-pos <x> <y>  where to put the window
  //   --window-size <w> <h> window size; the game is scaled to fit
  //   --couch-slot <n>    couch co-op: size and place this window as tile n
  //                       (0 = left, 1 = right) of two side by side across
  //                       the screen (see scripts/couch.sh)
  bool embeddedMode = false;
  bool connectNamed = false;  // --connect given: never fall back to solo
  bool startAtHeroes = false; // --start-at-heroes: past title and home
  bool startPlaying = false;  // --start-playing: as the hero last chosen
  HomeScreen::selfPath = argv[0];
  std::string autoplayName;
  int quitAfterFrames = 0; // --quit-after: 0 = never
  int controllerIndex = 0;
  bool controllerChosen = false;
  bool hasWindowPos = false;
  int windowX = 0, windowY = 0;
  int windowW = 0, windowH = 0;
  int couchSlot = -1;
  bool promptsOn = false, promptsReset = false;
  bool profileReset = false; // --reset-profile
  float startZoom = 0.0f;    // --zoom, 0 = the default
  bool lookLab = false;      // --look-lab
  LookLab::Options lookLabOptions;
  std::string serverAddress = Config::Network::SERVER_ADDRESS;
  uint16_t serverPort = Config::Network::PORT;
  bool directNamed = false;  // --direct given
  bool directFailed = false; // --direct, and nobody answered
  for (int i = 1; i < argc; i++) {
    std::string arg = argv[i];
    if (arg == "--test-mode") {
      Config::TestMode::testConfig.enabled = true;
      Logger::info("Test mode enabled");
    } else if (arg == "--embedded") {
      embeddedMode = true;
      Logger::info("Embedded server mode enabled");
    } else if (arg == "--autoplay" && i + 1 < argc) {
      // Demo recordings: skip the menus, play this hero, and let the CPU
      // pilot drive it (with --embedded).
      autoplayName = argv[++i];
      ServerGameState::autopilotHumans = true;
    } else if (arg == "--scripted") {
      // After --autoplay: straight into play as that hero, but the keys come
      // from test_input.txt (--test-mode), not the CPU pilot. For recording a
      // move on cue.
      ServerGameState::autopilotHumans = false;
    } else if (arg == "--classic-crew") {
      // CPU crew on the old CrewPilot rules instead of the crew brain
      // (with --embedded), to compare the two.
      ServerGameState::useCrewBrain = false;
    } else if (arg == "--training") {
      // Training dummies, no crew (with --embedded).
      MatchDirector::trainingMode = true;
      ArenaView::trainingRoom = true;
      Logger::info("Training mode enabled");
    } else if (arg == "--hero-tutorial") {
      // The hero's lessons, in the training room (HeroTutorial.h; with
      // --embedded).
      MatchDirector::trainingMode = true;
      MatchDirector::tutorialMode = true;
      ArenaView::trainingRoom = true;
      Logger::info("Hero tutorial enabled");
    } else if (arg == "--lesson" && i + 1 < argc) {
      // Debug (with --hero-tutorial): open on this lesson, counted from 1.
      HeroTutorial::firstLesson = std::max(0, std::atoi(argv[++i]) - 1);
    } else if (arg == "--prompts") {
      // One-time tutorial prompts, normally off (the tutorial run turns
      // them on): try them in any run.
      promptsOn = true;
    } else if (arg == "--reset-profile") {
      // Debug: forget this player's whole save (tutorial, prompts, meter
      // layout) and start fresh. settings.ini is not touched.
      profileReset = true;
    } else if (arg == "--prompts-reset") {
      // Forget which prompts this player has seen (with --prompts).
      promptsReset = true;
    } else if (arg == "--instance") {
      // INSTANCE_0.md: a dungeon run on the instance map (with --embedded).
      MatchDirector::instanceMode = true;
      Logger::info("Instance mode enabled");
    } else if (arg == "--pack-trial") {
      // MPLUS_SPIKE.md: rounds are Mythic+ pack trials (with --embedded).
      MatchDirector::packTrialMode = true;
      Logger::info("Pack trial mode enabled");
    } else if (arg == "--exit-now") {
      // Debug (with --embedded --instance): win the run a few seconds in
      // (default 5), the crew near the exit, to reach the ending quickly.
      ServerGameState::debugExitNowSec = 5.0f;
      if (i + 1 < argc && argv[i + 1][0] != '-') {
        ServerGameState::debugExitNowSec =
            static_cast<float>(std::atof(argv[++i]));
      }
    } else if (arg == "--moment" && i + 1 < argc) {
      ServerGameState::debugMoment = argv[++i];
      if (i + 1 < argc && argv[i + 1][0] != '-') {
        ServerGameState::debugMomentDelaySec =
            static_cast<float>(std::atof(argv[++i]));
      }
    } else if (arg == "--look-lab") {
      // The hero look lab's scene in the engine (LookLab.h).
      lookLab = true;
      if (i + 1 < argc && argv[i + 1][0] != '-')
        lookLabOptions.hero = argv[++i];
    } else if (arg == "--look-lab-shot" && i + 1 < argc) {
      lookLabOptions.screenshot = argv[++i];
      lookLabOptions.quitAfterShot = true;
    } else if (arg == "--look-lab-frame" && i + 1 < argc) {
      lookLabOptions.frame = static_cast<float>(std::atof(argv[++i]));
    } else if (arg == "--look-lab-off" && i + 1 < argc) {
      // Turn one technique off by its field name (LiveHeroes::Techniques).
      const std::string t = argv[++i];
      LiveHeroes::Techniques &k = LiveHeroes::techniques();
      bool *f = t == "outline"      ? &k.outline
                : t == "hullSmooth" ? &k.hullSmooth
                : t == "perPart"    ? &k.perPart
                : t == "camWidth"   ? &k.camWidth
                : t == "toon"       ? &k.toon
                : t == "fill"       ? &k.fill
                : t == "blinds"     ? &k.blinds
                : t == "cast"       ? &k.cast
                : t == "room"       ? &k.room
                : t == "grade"      ? &k.grade
                : t == "film"       ? &k.film
                                    : nullptr;
      if (!f) {
        Logger::error("--look-lab-off: no technique " + t);
        return EXIT_FAILURE;
      }
      *f = false;
    } else if (arg == "--look-lab-no-panel") {
      lookLabOptions.panel = false;
    } else if (arg == "--zoom" && i + 1 < argc) {
      // Start with the world this much magnified (the wheel changes it).
      startZoom = static_cast<float>(std::atof(argv[++i]));
    } else if (arg == "--record" && i + 1 < argc) {
      Config::TestMode::testConfig.recordInterval = std::atoi(argv[++i]);
    } else if (arg == "--quit-after" && i + 1 < argc) {
      // Demo recordings (tools/demo/): close after this many seconds of
      // play, or a few seconds after an instance run ends.
      quitAfterFrames = std::atoi(argv[++i]) * 60;
      if (quitAfterFrames <= 0) {
        Logger::error("--quit-after takes a number of seconds above 0");
        return 1;
      }
    } else if (arg == "--controller" && i + 1 < argc) {
      std::string value = argv[++i];
      const bool isNumber =
          !value.empty() && value.size() <= 2 &&
          value.find_first_not_of("0123456789") == std::string::npos;
      if (value != "none" && !isNumber) {
        Logger::error("--controller takes a number (0 = first) or \"none\"");
        return EXIT_FAILURE;
      }
      controllerIndex = value == "none" ? -1 : std::atoi(value.c_str());
      controllerChosen = true;
    } else if (arg == "--window-pos" && i + 2 < argc) {
      hasWindowPos = true;
      windowX = std::atoi(argv[++i]);
      windowY = std::atoi(argv[++i]);
    } else if (arg == "--window-size" && i + 2 < argc) {
      windowW = std::atoi(argv[++i]);
      windowH = std::atoi(argv[++i]);
      if (windowW <= 0 || windowH <= 0) {
        Logger::error("--window-size takes a width and height above 0");
        return EXIT_FAILURE;
      }
    } else if (arg == "--couch-slot" && i + 1 < argc) {
      couchSlot = std::atoi(argv[++i]);
      if (couchSlot < 0 || couchSlot > 1) {
        Logger::error("--couch-slot takes 0 (left) or 1 (right)");
        return EXIT_FAILURE;
      }
    } else if (arg == "--admin") {
      // Admin mode (AdminMode.h): Start a hosted run with 1 to 3 humans.
      AdminMode::enable();
    } else if (arg == "--start-at-heroes") {
      // Direct relaunches the client with this (see LobbyScreen.h).
      startAtHeroes = true;
    } else if (arg == "--start-playing") {
      // Solo with AI and Training do with this (see HomeScreen.h).
      startPlaying = true;
    } else if ((arg == "--connect" || arg == "--direct") && i + 1 < argc) {
      serverAddress = argv[++i];
      // "host:port" is read as such; anything else is tried as given.
      const HostAddress::Parsed named = HostAddress::parse(serverAddress);
      if (named.ok) {
        serverAddress = named.host;
        serverPort = named.port;
      }
      if (arg == "--direct") {
        directNamed = true;
      } else {
        connectNamed = true;
      }
    } else if (arg == "--map" && i + 1 < argc) {
      MapSelectionState::instance().setSelectedMap(argv[++i]);
    }
  }
  // A tutorial is played by the player, whatever else was asked for.
  if (MatchDirector::tutorialMode)
    ServerGameState::autopilotHumans = false;

  // GAMBIT_TEST_SCRIPTS=a.txt:b.txt: scripted input for a client and the
  // clients it starts (Solo, Training, Direct relaunch the process): this
  // process takes the first script and leaves the rest in the environment
  // for the next. A test hook; it turns on --test-mode.
#ifndef _WIN32
  if (const char *scripts = std::getenv("GAMBIT_TEST_SCRIPTS")) {
    const std::string list = scripts;
    const size_t colon = list.find(':');
    Config::TestMode::testConfig.enabled = true;
    Config::TestMode::testConfig.inputCommandPath = list.substr(0, colon);
    if (colon == std::string::npos) {
      unsetenv("GAMBIT_TEST_SCRIPTS");
    } else {
      setenv("GAMBIT_TEST_SCRIPTS", list.substr(colon + 1).c_str(), 1);
    }
  }
#endif

  // Training is a plain room unless --map names another map.
  bool mapNamed = false;
  for (int i = 1; i < argc; i++) {
    if (std::string(argv[i]) == "--map")
      mapNamed = true;
  }

  // The player's own save (PlayerProfile.h): the tutorial, the prompts seen,
  // the meter layout. A test or demo run (--test-mode, --autoplay) neither
  // reads nor writes a player's file unless GAMBIT_PROFILE_FILE names one.
  {
    const bool scripted =
        Config::TestMode::testConfig.enabled || !autoplayName.empty();
    const bool named = std::getenv("GAMBIT_PROFILE_FILE") != nullptr;
    PlayerProfile::store().open(
        scripted && !named ? "" : PlayerProfile::defaultPath(couchSlot),
        static_cast<float>(Config::Screen::WIDTH),
        static_cast<float>(Config::Screen::HEIGHT));
    if (profileReset)
      PlayerProfile::store().reset();
  }

  // First boot (TitleScreen.h): until the tutorial is finished, a client
  // that was not told where to go opens on the title and plays the crash and
  // the tutorial, the instance run as Wade, on a server of its own, even if
  // one is running on this machine.
  {
    const bool toldWhereToGo =
        embeddedMode || connectNamed || directNamed || startAtHeroes ||
        startPlaying || mapNamed || couchSlot >= 0 || !autoplayName.empty() ||
        MatchDirector::trainingMode || MatchDirector::instanceMode ||
        MatchDirector::packTrialMode;
    if (Title::opensOnTutorial(PlayerProfile::store().get().tutorialCompleted,
                               toldWhereToGo)) {
      Title::setFirstBoot(true);
      embeddedMode = true;
      MatchDirector::instanceMode = true;
      MatchDirector::openingCrash = true;
      promptsOn = true;
      Logger::info("First boot: title, crash, then the tutorial as Wade");
    }
  }
  if (MatchDirector::trainingMode && !mapNamed) {
    MapSelectionState::instance().setSelectedMap("assets/maps/training.tmx");
  }
  if (MatchDirector::instanceMode && !mapNamed) {
    MapSelectionState::instance().setSelectedMap(INSTANCE_MAP);
  }

  // Load item definitions
  if (!ItemRegistry::instance().loadFromCSV("assets/items.csv")) {
    Logger::error("Failed to load items.csv - inventory will be empty");
  }

  // Create client with appropriate transport
  std::unique_ptr<GameSession> gameSession;
  NetworkClient *clientPtr = nullptr;

  if (embeddedMode) {
    // Embedded server mode: client and server in same process
    gameSession = GameSession::create();
    if (!gameSession) {
      Logger::error("Failed to create embedded game session");
      return EXIT_FAILURE;
    }
    clientPtr = gameSession->getClient();
  } else {
    // Network mode: connect to remote server
    static auto transport = std::make_unique<ENetTransport>();
    // No flags: only a look for a server on this machine, which answers at
    // once or not at all. Don't hold up the window for the full timeout.
    if (!connectNamed && !directNamed)
      transport->setConnectTimeout(700);
    static NetworkClient networkClient(std::move(transport));
    // A host with a password: the lobby that started this client (Direct)
    // handed it over in the environment, not on the command line.
    {
      std::string joinPassword = PasswordAuth::takeJoinPassword();
      networkClient.setPassword(joinPassword);
      PasswordAuth::wipe(joinPassword);
    }
    Logger::info("Connecting to " + serverAddress + ":" +
                 std::to_string(serverPort));
    if (!networkClient.connect(serverAddress, serverPort)) {
      if (connectNamed) {
        Logger::error("Could not reach a server at " + serverAddress +
                      ". Start ./build/Server first, or run with --embedded.");
        return EXIT_FAILURE;
      }
      // No flags and no server running: start on this machine, so the home
      // screen still opens, and Solo with AI and Training work. The lobby's
      // Direct then tries the host saved in Settings
      // (HomeScreen::embeddedServer). A --direct client whose host answered a
      // moment ago and has gone since lands here too, in the lobby, with a note
      // (directFailed).
      directFailed = directNamed;
      startAtHeroes = false;
      Logger::info("No server at " + serverAddress +
                   ": running the server in this process");
      embeddedMode = true;
      gameSession = GameSession::create();
      if (!gameSession) {
        Logger::error("Failed to create embedded game session");
        return EXIT_FAILURE;
      }
      clientPtr = gameSession->getClient();
    } else {
      clientPtr = &networkClient;
      // The server says which map it hosts; load that one, whatever flags
      // this client was started with. A tester who left off --instance
      // still lands in Instance 0 (PLAYTEST.md).
      std::string hostedPath;
      uint8_t hostedMode = MapMode::Arena;
      const bool told =
          networkClient.awaitMapInfo(3000, hostedPath, hostedMode);
      if (!told && networkClient.authProblem() != PasswordAuth::Problem::None) {
        // The server turned this client away at the password. Named flags
        // are an error; with none, run on this machine as if nobody answered.
        const bool needs =
            networkClient.authProblem() == PasswordAuth::Problem::NeedsPassword;
        Logger::error(std::string("The server at ") + serverAddress +
                      (needs ? " needs a password: join it from Direct in the "
                               "lobby, or set GAMBIT_JOIN_PASSWORD"
                             : " did not accept the password"));
        if (connectNamed)
          return EXIT_FAILURE;
        directFailed = directNamed;
        startAtHeroes = false;
        embeddedMode = true;
        gameSession = GameSession::create();
        if (!gameSession) {
          Logger::error("Failed to create embedded game session");
          return EXIT_FAILURE;
        }
        clientPtr = gameSession->getClient();
      }
      // The path comes over the wire: only a map under assets/maps is loaded.
      const bool safe = hostedPath.rfind("assets/maps/", 0) == 0 &&
                        hostedPath.find("..") == std::string::npos;
      if (told && !safe) {
        Logger::info("The server named a map outside assets/maps (" +
                     hostedPath + "): ignored");
      }
      if (told && safe) {
        const std::string mine =
            MapSelectionState::instance().getSelectedMapPath();
        if (hostedPath != mine) {
          Logger::info("The server hosts " + hostedPath +
                       " (this client was set for " + mine +
                       "): loading the server's map");
        }
        MapSelectionState::instance().setSelectedMap(hostedPath);
        MatchDirector::instanceMode = hostedMode == MapMode::Instance;
        MatchDirector::trainingMode = hostedMode == MapMode::Training;
        MatchDirector::packTrialMode = hostedMode == MapMode::PackTrial;
        ArenaView::trainingRoom = MatchDirector::trainingMode;
      } else if (!told && !embeddedMode) {
        Logger::info(
            "The server did not say which map it hosts (an older server?); "
            "loading " +
            MapSelectionState::instance().getSelectedMapPath());
      }
    }
  }
  HomeScreen::embeddedServer = embeddedMode;

  // A relaunched client gets its hero back: it shows the server the token
  // it was handed last time. The answer comes before any world state.
  uint8_t rejoinedCharacter = 0;
  uint64_t sessionToken = 0; // what this session was dealt
  if (!embeddedMode) {
    const std::string tokenPath = rejoinTokenPath(couchSlot);
    const NetworkClient::Greeting g =
        clientPtr->greet(loadRejoinToken(tokenPath), 3000);
    if (g.answered) {
      saveRejoinToken(tokenPath, g.token);
      sessionToken = g.token;
    }
    if (g.rejoined) {
      rejoinedCharacter = g.characterId;
      Logger::info("Rejoined: back on hero " + std::to_string(g.heroId));
    }
  }

  NetworkClient &client = *clientPtr;
  TextureManager::instance().onLoaded = [&client] { client.keepAlive(); };

  // The title until the tutorial is finished, the home screen after
  // (or, for --autoplay, straight into play).
  {
    Settings saved;
    saved.load(Settings::path());
    GameStateManager::instance().transitionTo(
        Title::launchState(PlayerProfile::store().get().tutorialCompleted));
    if (startPlaying && embeddedMode) {
      CharacterSelectionState::instance().setSelectedCharacter(
          CampHome::yourHero(static_cast<uint32_t>(saved.lastHero)));
      GameStateManager::instance().transitionTo(GameState::Playing);
    }
  }
  // A Direct client whose hero was held goes back into it, as a relaunch
  // after a lost connection does; otherwise Direct lands on hero select.
  if (startAtHeroes && !(directNamed && rejoinedCharacter != 0)) {
    GameStateManager::instance().transitionTo(GameState::CharacterSelect);
  } else if (rejoinedCharacter != 0) {
    CharacterSelectionState::instance().setSelectedCharacter(rejoinedCharacter);
    GameStateManager::instance().transitionTo(GameState::CharacterSelect);
    GameStateManager::instance().transitionTo(GameState::Playing);
  } else if (!autoplayName.empty()) {
    for (const CharacterDefinition &c :
         CharacterRegistry::instance().getAllCharacters()) {
      if (c.name == autoplayName) {
        CharacterSelectionState::instance().setSelectedCharacter(c.id);
        GameStateManager::instance().transitionTo(GameState::CharacterSelect);
        GameStateManager::instance().transitionTo(GameState::Playing);
        Logger::info("Autoplay: " + c.name);
      }
    }
  }

  // A client that was given its own controller keeps listening to it while
  // another window has the focus (two clients, one machine). Without the
  // flag only the focused window hears the controller, so several dev
  // clients do not all follow one pad.
  if (controllerChosen) {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  }

  // A resized window draws at full pixel density, so the scaled picture
  // stays sharp on Retina displays.
  // Full screen is remembered (Settings: fullscreen=). A couch co-op tile or
  // an explicit --window size is a deliberate layout and stays a window.
  Settings savedSettings;
  savedSettings.load(Settings::path());
  const bool startFullscreen =
      savedSettings.fullscreen && couchSlot < 0 && windowW <= 0;
  // High DPI so full screen on a Retina display stays sharp.
  const bool resized = couchSlot >= 0 || windowW > 0 || startFullscreen;
  Window window("Gambit Client", Config::Screen::WIDTH, Config::Screen::HEIGHT,
                resized);
  window.bindController(controllerIndex);
  window.initImGui();
  if (lookLab)
    return LookLab::run(window.getWindow(), lookLabOptions);
  if (couchSlot >= 0) {
    window.tileSideBySide(couchSlot, 2);
  } else if (windowW > 0) {
    window.setSize(windowW, windowH);
  }
  if (hasWindowPos)
    window.setPosition(windowX, windowY);
  if (startFullscreen)
    window.setFullscreen(true);
  GameLoop gameLoop;

  TiledMap map;
  std::string mapPath = MapSelectionState::instance().getSelectedMapPath();
  // After the host has named its map, so a joining player sees it right.
  LookStudy::useMap(mapPath);
  // Not inside assert(): Release builds compile asserts out, which skipped
  // the load and left the client with no ground to draw.
  if (!map.load(mapPath)) {
    Logger::error("Failed to load required map: " + mapPath);
    return EXIT_FAILURE;
  }

  CollisionSystem collisionSystem(map.getCollisionShapes(), &map.terrain());
  Logger::info("Client collision system initialized");

  Camera camera(Config::Screen::WIDTH, Config::Screen::HEIGHT);
  if (startZoom > 0.0f) {
    camera.zoom = std::clamp(startZoom, Config::Screen::WORLD_ZOOM_MIN,
                             Config::Screen::WORLD_ZOOM_MAX);
  }
  // The wheel zooms the world (not while a scripted moment holds the view).
  EventBus::instance().subscribe<MouseWheelEvent>(
      [&camera](const MouseWheelEvent &e) {
        if (camera.scripted || e.y == 0.0f)
          return;
        camera.zoom = std::clamp(
            camera.zoom * std::pow(Config::Screen::WORLD_ZOOM_STEP, e.y),
            Config::Screen::WORLD_ZOOM_MIN, Config::Screen::WORLD_ZOOM_MAX);
      });
  camera.setWorldBounds(map.getWorldWidth(), map.getWorldHeight());

  CollisionDebugRenderer collisionDebugRenderer(&camera, &collisionSystem);
  MusicZoneDebugRenderer musicZoneDebugRenderer(&camera, &map);

  uint32_t localPlayerId = (uint32_t)(uintptr_t)&client;
  WorldConfig world(map.getWorldWidth(), map.getWorldHeight(),
                    &collisionSystem);
  ClientPrediction clientPrediction(&client, localPlayerId, world);

  ObjectiveDebugRenderer objectiveDebugRenderer(&camera, &clientPrediction);

  InputSystem inputSystem(&clientPrediction, &collisionDebugRenderer,
                          &musicZoneDebugRenderer, &objectiveDebugRenderer);
  inputSystem.setCamera(&camera);
  inputSystem.setMouseOverHud([] {
    return ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureMouse;
  });
  // The unlocked camera scrolls from the screen edges, so the cursor must
  // not leave the window while it plays (the window lets go on focus loss).
  inputSystem.setMouseConfine(
      [&window](bool wanted) { window.setMouseConfineWanted(wanted); });
  clientPrediction.setCamera(&camera);

  // Initialize animation system first
  AnimationSystem animationSystem;

  // Create music system (zone-based)
  MusicSystem musicSystem(&clientPrediction, &map);
  // Hit sounds; MusicSystem has opened the audio device.
  SfxSystem sfxSystem(&clientPrediction);

  // Create remote player interpolation with animation system
  RemotePlayerInterpolation remoteInterpolation(localPlayerId,
                                                &animationSystem);

  // Create enemy interpolation with animation system
  EnemyInterpolation enemyInterpolation(&animationSystem);

  // Create combat system
  CombatSystem combatSystem(&client, &clientPrediction, &enemyInterpolation);

  RenderSystem renderSystem(&window, &clientPrediction, &remoteInterpolation,
                            &enemyInterpolation, &camera, &map,
                            &collisionDebugRenderer, &musicZoneDebugRenderer,
                            &objectiveDebugRenderer);

  // Create damage number system
  DamageNumberSystem damageNumberSystem(&camera,
                                        renderSystem.getSpriteRenderer());

  // Create effect tracker
  EffectTracker effectTracker;

  UISystem uiSystem(&window, &clientPrediction, &client, &damageNumberSystem,
                    &effectTracker, &remoteInterpolation, &enemyInterpolation,
                    &camera);

  if (directFailed) {
    GameStateManager::instance().transitionTo(GameState::MainMenu);
    HostAddress::Parsed gone;
    gone.host = serverAddress;
    gone.port = serverPort;
    uiSystem.openOnDirect(Text::fmt(Text::Id::LobbyDirectHostGone,
                                    {{"host", HostAddress::display(gone)}}));
  }

  // The match as the client sees it, and the view that draws it.
  ArenaClient arenaClient;
  // Music follows the match: phase, the party's state, the biome.
  musicSystem.setArena(&arenaClient);
  ArenaView arenaView(&arenaClient, &clientPrediction, &effectTracker, &camera);
  uiSystem.setArenaView(&arenaView);
  // Scripted camera moments (CameraMomentClient.h): shared with the browser.
  CameraMoments::setUpClient(camera, map, clientPrediction, arenaClient);
  // The dungeon exit's ending: the overworld b-roll and the title
  // (RunEndingClient.h).
  RunEnding::setUpClient(clientPrediction, arenaClient);
  // The meter windows keep their layout in the player profile (opened above).
  arenaView.useMeterLayout(&PlayerProfile::store(),
                           Meters::layoutFilePath(couchSlot));
  // One-time tutorial prompts (PromptsClient.h): off unless this is a first
  // boot (the tutorial) or --prompts.
  Prompts::setUpClient(arenaClient, clientPrediction, couchSlot, promptsOn,
                       promptsReset);
  // MILES' keyboard.
  MilesTerminalUi::setUpClient(arenaClient, clientPrediction);
  if (!ServerGameState::debugMoment.empty() &&
      CameraMoments::table().indexOf(ServerGameState::debugMoment) == 0) {
    Logger::error("--moment: no camera moment named '" +
                  ServerGameState::debugMoment + "'");
    return EXIT_FAILURE;
  }
  if (!ServerGameState::debugMoment.empty() &&
      !CameraMoments::table()
           .byIndex(
               CameraMoments::table().indexOf(ServerGameState::debugMoment))
           ->onThisMap) {
    Logger::error("--moment: '" + ServerGameState::debugMoment +
                  "' looks at something this map does not have");
    return EXIT_FAILURE;
  }
  // Esc closes the settings panel or suit screen before it pauses.
  inputSystem.setOverlayCloser(
      [&uiSystem](GameState state) { return uiSystem.closeTopOverlay(state); });
  // The look: dark world, light pools, cast shadows, bloom and grade.
  arenaView.setPresentation(renderSystem.getPresentation());
  // LookStudy "dress": extra set dressing, looks only.
  const std::vector<MapProp> studyProps =
      LookStudy::on("dress") || LookStudy::on("air")
          ? LookStudy::dress(map.getProps(), map.terrain())
          : std::vector<MapProp>();
  arenaView.setProps(studyProps.empty() ? &map.getProps() : &studyProps);
  uiSystem.setPresentation(renderSystem.getPresentation());
  renderSystem.setLegacyEntityRendering(false);

  // Load local player animations
  Player &localPlayer = clientPrediction.getLocalPlayerMutable();
  AnimationAssetLoader::loadPlayerAnimations(
      *localPlayer.getAnimationController(), "assets/player_animated.png");
  animationSystem.registerEntity(&localPlayer);

  // A network client that loses its connection says so, tries again by
  // itself and lands back on its own hero (ClientReconnect.h).
  std::unique_ptr<ClientReconnect> reconnect;
  if (!gameSession) {
    const std::string tokenPath = rejoinTokenPath(couchSlot);
    ClientReconnect::Settings link;
    link.host = serverAddress;
    link.port = serverPort;
    reconnect = std::make_unique<ClientReconnect>(
        client, link, sessionToken,
        [tokenPath](uint64_t token) { saveRejoinToken(tokenPath, token); });
    reconnect->expectRejoin = [] {
      return showsMatchWorld(GameStateManager::instance().getCurrentState()) &&
             CharacterSelectionState::instance().hasSelection();
    };
    reconnect->onReset = [&] {
      clientPrediction.resetForReconnect();
      RunRecap::connectionChanged();
      remoteInterpolation.resetForReconnect();
      enemyInterpolation.resetForReconnect();
      effectTracker.resetForReconnect();
      damageNumberSystem.resetForReconnect();
      arenaClient.resetForReconnect();
    };
    reconnect->onBack = [&](bool rejoined, uint32_t heroId,
                            uint8_t characterId) {
      auto &state = GameStateManager::instance();
      if (rejoined) {
        // Their own hero, where it stands: straight back into play.
        CharacterSelectionState::instance().setSelectedCharacter(characterId);
        if (state.getCurrentState() != GameState::Playing) {
          state.transitionTo(GameState::CharacterSelect);
          state.transitionTo(GameState::Playing);
        }
        Logger::info("Rejoined: back on hero " + std::to_string(heroId));
      } else if (showsMatchWorld(state.getCurrentState())) {
        // The server has no hero for us (it restarted, or let it go): pick
        // again rather than play a hero nobody is driving.
        CharacterSelectionState::instance().reset();
        clientPrediction.getLocalPlayerMutable().characterId = 0;
        state.transitionTo(GameState::CharacterSelect);
      }
    };
    uiSystem.setReconnect(reconnect.get());
  }

  // Initialize test input reader if test mode enabled
  std::unique_ptr<TestInputReader> testInputReader;
  if (Config::TestMode::testConfig.enabled) {
    testInputReader = std::make_unique<TestInputReader>(
        Config::TestMode::testConfig.inputCommandPath);
  }

  // ImGui's SDL backend ignores events that do not belong to a window, so
  // scripted events must carry ours.
  const Uint32 testWindowId = SDL_GetWindowID(window.getWindow());

  bool testShift = false; // held by the script
  // Where scripted test input last put the mouse.
  int testMouseX = Config::Screen::WIDTH / 2;
  int testMouseY = Config::Screen::HEIGHT / 2;

  // Subscribe to UpdateEvent for network processing
  EventBus::instance().subscribe<UpdateEvent>([&](const UpdateEvent &e) {
    // Test mode: process input commands and capture screenshots
    if (Config::TestMode::testConfig.enabled && testInputReader) {
      testInputReader->tick();

      // Try to read next command
      auto command = testInputReader->readNextCommand();
      if (command) {
        switch (command->type) {
        case TestInputReader::CommandType::KEY_DOWN: {
          SDL_Scancode scancode =
              TestInputReader::stringToScancode(command->stringArg);
          if (scancode != SDL_SCANCODE_UNKNOWN) {
            SDL_Event keyEvent;
            SDL_zero(keyEvent);
            keyEvent.key.windowID = testWindowId;
            keyEvent.type = SDL_KEYDOWN;
            keyEvent.key.keysym.scancode = scancode;
            keyEvent.key.keysym.sym = SDL_GetKeyFromScancode(scancode);
            if (scancode == SDL_SCANCODE_LSHIFT) {
              testShift = keyEvent.type == SDL_KEYDOWN;
            }
            keyEvent.key.keysym.mod = testShift ? KMOD_LSHIFT : KMOD_NONE;
            SDL_PushEvent(&keyEvent);
          }
          break;
        }
        case TestInputReader::CommandType::KEY_UP: {
          SDL_Scancode scancode =
              TestInputReader::stringToScancode(command->stringArg);
          if (scancode != SDL_SCANCODE_UNKNOWN) {
            SDL_Event keyEvent;
            SDL_zero(keyEvent);
            keyEvent.key.windowID = testWindowId;
            keyEvent.type = SDL_KEYUP;
            keyEvent.key.keysym.scancode = scancode;
            keyEvent.key.keysym.sym = SDL_GetKeyFromScancode(scancode);
            if (scancode == SDL_SCANCODE_LSHIFT) {
              testShift = keyEvent.type == SDL_KEYDOWN;
            }
            keyEvent.key.keysym.mod = testShift ? KMOD_LSHIFT : KMOD_NONE;
            SDL_PushEvent(&keyEvent);
          }
          break;
        }
        case TestInputReader::CommandType::TEXT: {
          // As the OS delivers typed characters (SDL_TEXTINPUT holds up
          // to 31 bytes), which is what a focused ImGui text field reads.
          const std::string &text = command->stringArg;
          for (size_t at = 0; at < text.size(); at += 16) {
            SDL_Event textEvent;
            SDL_zero(textEvent);
            textEvent.type = SDL_TEXTINPUT;
            textEvent.text.windowID = testWindowId;
            std::snprintf(textEvent.text.text, sizeof(textEvent.text.text),
                          "%s", text.substr(at, 16).c_str());
            SDL_PushEvent(&textEvent);
          }
          break;
        }
        case TestInputReader::CommandType::SCREENSHOT: {
          std::string filename = Config::TestMode::testConfig.screenshotPath;
          if (!command->stringArg.empty()) {
            filename = "test_output/" + command->stringArg + ".png";
          }
          renderSystem.captureScreenshot(filename);
          break;
        }
        case TestInputReader::CommandType::MOUSE_MOVE: {
          testMouseX = command->intArg;
          testMouseY = command->intArg2;
          // Move the real pointer too: ImGui polls the global mouse
          // position every frame and would otherwise override the
          // scripted one, so UI hover and clicks would miss.
          SDL_WarpMouseInWindow(window.getWindow(), testMouseX, testMouseY);
          SDL_Event mouseEvent;
          SDL_zero(mouseEvent);
          mouseEvent.motion.windowID = testWindowId;
          mouseEvent.type = SDL_MOUSEMOTION;
          mouseEvent.motion.x = command->intArg;
          mouseEvent.motion.y = command->intArg2;
          mouseEvent.motion.xrel = 0;
          mouseEvent.motion.yrel = 0;
          mouseEvent.motion.state = 0;
          SDL_PushEvent(&mouseEvent);
          break;
        }
        case TestInputReader::CommandType::MOUSE_CLICK: {
          // Determine button
          Uint8 button = SDL_BUTTON_LEFT;
          if (command->stringArg == "right") {
            button = SDL_BUTTON_RIGHT;
          } else if (command->stringArg == "middle") {
            button = SDL_BUTTON_MIDDLE;
          }

          // Mouse down event
          SDL_Event mouseDownEvent;
          SDL_zero(mouseDownEvent);
          mouseDownEvent.button.windowID = testWindowId;
          mouseDownEvent.type = SDL_MOUSEBUTTONDOWN;
          mouseDownEvent.button.button = button;
          mouseDownEvent.button.clicks = 1;
          // Scripted clicks land where the script last moved the mouse
          // (there is no real pointer under a virtual display).
          int mouseX = testMouseX, mouseY = testMouseY;
          mouseDownEvent.button.x = mouseX;
          mouseDownEvent.button.y = mouseY;
          SDL_PushEvent(&mouseDownEvent);

          // Mouse up event (immediately after)
          SDL_Event mouseUpEvent;
          SDL_zero(mouseUpEvent);
          mouseUpEvent.button.windowID = testWindowId;
          mouseUpEvent.type = SDL_MOUSEBUTTONUP;
          mouseUpEvent.button.button = button;
          mouseUpEvent.button.clicks = 1;
          mouseUpEvent.button.x = mouseX;
          mouseUpEvent.button.y = mouseY;
          SDL_PushEvent(&mouseUpEvent);
          break;
        }
        case TestInputReader::CommandType::MOUSE_DOWN:
        case TestInputReader::CommandType::MOUSE_UP: {
          bool down = command->type == TestInputReader::CommandType::MOUSE_DOWN;
          SDL_Event buttonEvent;
          SDL_zero(buttonEvent);
          buttonEvent.button.windowID = testWindowId;
          buttonEvent.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
          buttonEvent.button.button = command->stringArg == "right"
                                          ? SDL_BUTTON_RIGHT
                                          : SDL_BUTTON_LEFT;
          buttonEvent.button.clicks = 1;
          buttonEvent.button.x = testMouseX;
          buttonEvent.button.y = testMouseY;
          SDL_PushEvent(&buttonEvent);
          break;
        }
        default:
          break;
        }
      }

      // Periodic screenshot capture
      Config::TestMode::testConfig.frameCount++;
      auto &testConfig = Config::TestMode::testConfig;
      // GAMBIT_RECORD_ALL=1 also records the menus (the dungeon exit's
      // ending ends on the title and the home screen).
      static const bool recordAll = std::getenv("GAMBIT_RECORD_ALL") != nullptr;
      if (testConfig.recordInterval > 0 &&
          testConfig.frameCount % testConfig.recordInterval == 0 &&
          (recordAll || GameStateManager::instance().getCurrentState() ==
                            GameState::Playing)) {
        char name[64];
        std::snprintf(name, sizeof(name), "test_output/rec_%05d.png",
                      ++testConfig.recordedFrames);
        renderSystem.captureScreenshot(name);
      }
      if (Config::TestMode::testConfig.frameCount %
              Config::TestMode::testConfig.screenshotInterval ==
          0) {
        renderSystem.captureScreenshot(
            Config::TestMode::testConfig.screenshotPath);
      }
    }
    // Poll window events
    window.pollEvents();

    // Process network events (embedded mode ticks both server and client)
    if (gameSession) {
      gameSession->tick();
    } else {
      client.run();
      if (reconnect)
        reconnect->tick(steadyMs());
    }

    // Auto-pickup detection for nearby world items
    GameState currentState = GameStateManager::instance().getCurrentState();
    if (currentState == GameState::Playing) {
      const Player &localPlayer = clientPrediction.getLocalPlayer();

      if (localPlayer.isAlive()) {
        const auto &worldItems = clientPrediction.getWorldItems();
        constexpr float PICKUP_RADIUS = 32.0f;

        for (const auto &[worldItemId, worldItem] : worldItems) {
          // Arena pickups (infusions, scrap, medkits) are collected by the
          // server when you walk over them.
          if (worldItem.itemId >= Arena::PickupId::InfusionBase)
            continue;
          float dx = localPlayer.x - worldItem.x;
          float dy = localPlayer.y - worldItem.y;
          float distanceSquared = dx * dx + dy * dy;

          if (distanceSquared <= PICKUP_RADIUS * PICKUP_RADIUS) {
            // Send pickup request to server
            ItemPickupRequestPacket packet;
            packet.worldItemId = worldItemId;
            client.send(serialize(packet));

            Logger::debug("Requesting pickup of world item " +
                          std::to_string(worldItemId));
            break; // Only one item per frame
          }
        }
      }
    }

    // --quit-after: frames of play (counted while Playing), and an
    // instance run that has ended closes the demo 5 s later.
    if (quitAfterFrames > 0 &&
        GameStateManager::instance().getCurrentState() == GameState::Playing) {
      static int playedFrames = 0, endedFrames = -1;
      playedFrames++;
      MatchDirector *director =
          gameSession && gameSession->getServerState()
              ? gameSession->getServerState()->getMatchDirector()
              : nullptr;
      // What happens, for the demo's captions (tools/demo/): each line is
      // the recorded frame it happened at, then the text.
      if (director && MatchDirector::instanceMode &&
          Config::TestMode::testConfig.recordInterval > 0) {
        static FILE *events = std::fopen("test_output/demo_events.txt", "w");
        static uint8_t doorsWas = 0;
        static int pullWas = 0;
        static std::unordered_map<uint32_t, int> bossWas; // 1 pulled, 2 dead
        const int at = Config::TestMode::testConfig.recordedFrames;
        auto note = [&](const std::string &text) {
          if (!events)
            return;
          std::fprintf(events, "%d\t%s\n", at, text.c_str());
          std::fflush(events);
        };
        auto segmentOf = [](int pull) {
          return pull <= 5 ? 1 : pull <= 8 ? 2 : 3;
        };
        static const char *SEGMENTS[] = {"", "the Yard (segment 1)",
                                         "the Brood Pens (segment 2)",
                                         "the Altar approach (segment 3)"};
        const auto &run = director->instanceRun();
        if (run.doorsOpen != doorsWas) {
          note("Door " +
               std::to_string(
                   static_cast<int>(std::bitset<32>(run.doorsOpen).count())) +
               " of 4 opens");
          doorsWas = run.doorsOpen;
        }
        EnemySystem *enemies = gameSession->getServerState()->getEnemySystem();
        assert(enemies);
        int engaged = 0;
        for (const auto &[id, e] : enemies->getEnemies()) {
          if (e.mob == Arena::InstanceMob::None)
            continue;
          const bool dead = e.state == EnemyState::Dead;
          if (!dead && !e.campGuard && e.pull > 0 &&
              (engaged == 0 || e.pull < engaged)) {
            engaged = e.pull;
          }
          if (!e.isBoss())
            continue;
          const int now = dead ? 2 : (e.campGuard ? 0 : 1);
          int &was = bossWas[id];
          const std::string name = Arena::instanceMobDef(e.mob).name;
          if (now == 1 && was == 0)
            note("Boss: " + name + " is pulled");
          if (now == 2 && was != 2)
            note(name + " is down");
          was = now;
        }
        if (engaged > pullWas) {
          if (segmentOf(engaged) != segmentOf(std::max(1, pullWas)) ||
              pullWas == 0) {
            note(std::string("Into ") + SEGMENTS[segmentOf(engaged)]);
          }
          note("Pull " + std::to_string(engaged) + " of 15");
          pullWas = engaged;
        }
        if (run.finished && endedFrames < 0) {
          note(run.failed ? "The crew wipes: the run is over"
                          : "Run finished in the last boss room");
        }
      }
      if (endedFrames < 0 && director && MatchDirector::instanceMode &&
          director->instanceRun().finished) {
        endedFrames = playedFrames;
        Logger::info(std::string("Demo: the instance run ended (") +
                     (director->instanceRun().failed ? "wiped" : "finished") +
                     ")");
      }
      if (playedFrames >= quitAfterFrames ||
          (endedFrames >= 0 && playedFrames - endedFrames >= 5 * 60)) {
        Logger::info("Demo: closing after " +
                     std::to_string(playedFrames / 60) + " s of play");
        gameLoop.stop();
      }
    }

    // Stop the game loop if window is closed
    if (!window.isOpen()) {
      gameLoop.stop();
    }

    // Log every second to verify target FPS
    if (e.frameNumber % Config::Timing::LOG_FRAME_INTERVAL == 0) {
      Logger::debug("Frame: " + std::to_string(e.frameNumber) +
                    " (deltaTime: " + std::to_string(e.deltaTime) + "ms)");
    }
  });

  // Subscribe to LocalInputEvent for testing (log when any input changes)
  bool lastInputState = false;
  EventBus::instance().subscribe<LocalInputEvent>(
      [&](const LocalInputEvent &e) {
        bool hasInput = e.moveLeft || e.moveRight || e.moveUp || e.moveDown;
        if (hasInput && !lastInputState) {
          Logger::info("Input active - L:" + std::to_string(e.moveLeft) +
                       " R:" + std::to_string(e.moveRight) +
                       " U:" + std::to_string(e.moveUp) +
                       " D:" + std::to_string(e.moveDown) +
                       " Seq:" + std::to_string(e.inputSequence));
        }
        lastInputState = hasInput;
      });

  // Set up objective event handlers (InteractInputEvent + ObjectiveState
  // packets) in ClientPrediction (shared with WASM client)
  clientPrediction.setupObjectiveEventHandlers();

  // A demo recording (--record with --quit-after) fast-forwards: only the
  // frames it saves are drawn (the next update saves the one drawn now),
  // and the loop runs as fast as it can. Menus and the intro draw every
  // frame. About six times faster under software GL.
  if (Config::TestMode::testConfig.enabled &&
      Config::TestMode::testConfig.recordInterval > 0 && quitAfterFrames > 0) {
    gameLoop.setFastForward([] {
      const auto &test = Config::TestMode::testConfig;
      return GameStateManager::instance().getCurrentState() !=
                 GameState::Playing ||
             (test.frameCount + 1) % test.recordInterval == 0;
    });
  }

  // Run the game loop
  gameLoop.run();
  TextureManager::instance().cancelPrefetch();

  client.send("Window closed, disconnecting from Gambit Server!");
  client.disconnect();

  return EXIT_SUCCESS;
}
