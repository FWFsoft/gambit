cmake_minimum_required(VERSION 3.16)

# Groot2 live view of the CPU crew's behaviour trees (CrewBrain::enableGroot).
# Needs a vcpkg whose behaviortree-cpp has the groot feature (CI pins one).
# Turn it off to build without ZeroMQ. Must be set before project() so vcpkg
# installs the manifest feature. Native only: the WASM build never has it.
option(GAMBIT_WITH_GROOT "Build the Groot2 publisher for the crew trees" ON)
if(GAMBIT_WITH_GROOT)
    list(APPEND VCPKG_MANIFEST_FEATURES groot)
endif()

project(GameEngine)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Text (include/Text.h) finds assets/text/ from the working directory, or
# from here when a test runs in the build directory.
add_compile_definitions(GAMBIT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

# Code coverage options
option(ENABLE_COVERAGE "Enable code coverage" OFF)

# A plain `cmake ..` (no build type) is what `make build` and the skills do.
# Without this it compiles at -O0, and the game runs at a fraction of 60 FPS.
# -O2 without NDEBUG: optimised, with every assert still on (Tiger Style).
# Coverage builds and explicit build types (Debug, Release...) are left alone.
if(NOT CMAKE_BUILD_TYPE AND NOT ENABLE_COVERAGE AND NOT MSVC)
    add_compile_options(-O2)
endif()

# Windows (MSVC): the tester build (.github/workflows/build.yml,
# windows-build; docs/WINDOWS_TESTERS.md). Release, but with asserts kept
# like the native -O2 build: NDEBUG is taken out of the Release flags.
# SDL_MAIN_HANDLED: our main() stays main() (no SDL2main), a console app,
# so testers see the log.
if(MSVC)
    add_compile_definitions(SDL_MAIN_HANDLED NOMINMAX _USE_MATH_DEFINES
                            _CRT_SECURE_NO_WARNINGS)
    add_compile_options(/utf-8 /bigobj /Zc:__cplusplus /EHsc)
    foreach(flags CMAKE_CXX_FLAGS_RELEASE CMAKE_C_FLAGS_RELEASE)
        string(REPLACE "/DNDEBUG" "" ${flags} "${${flags}}")
    endforeach()
endif()

# Emscripten detection
if(EMSCRIPTEN)
    message(STATUS "Building for WebAssembly with Emscripten")

    # Compile-time flags (Emscripten port headers)
    set(EM_COMPILE_FLAGS
        "-sUSE_SDL=2"
        "-sUSE_SDL_IMAGE=2"
        "-sUSE_SDL_MIXER=2"
    )

    # Link-time flags (all port and runtime settings)
    set(EM_LINK_FLAGS
        "-sUSE_SDL=2"
        "-sUSE_SDL_IMAGE=2"
        "-sUSE_SDL_MIXER=2"
        "-sSDL2_IMAGE_FORMATS=[\"png\",\"jpg\"]"
        "-sUSE_WEBGL2=1"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sALLOW_MEMORY_GROWTH=1"
        "--preload-file" "${CMAKE_SOURCE_DIR}/assets@assets"
        # The page around the game: fit-to-window canvas, fullscreen
        # button, loading bar. Logs go to the browser console only.
        "--shell-file" "${CMAKE_SOURCE_DIR}/web/shell.html"
        # The player's save: IDBFS mounted at /persist before main runs.
        "-lidbfs.js"
        "--pre-js" "${CMAKE_SOURCE_DIR}/web/idbfs_pre.js"
    )
    # add_compile_options(-O2) above only reaches the compile step. emcc's
    # own -O level is taken at link: without it the link is -O0, so the
    # wasm skips wasm-opt and the JS glue keeps ASSERTIONS and
    # stack-cookie checks. C/C++ asserts are unaffected (no NDEBUG).
    if(NOT CMAKE_BUILD_TYPE AND NOT ENABLE_COVERAGE)
        list(APPEND EM_LINK_FLAGS "-O2")
    endif()
    if(GAMBIT_WASM_PROFILE)
        # Keep function names in the wasm for Chrome's Performance panel.
        list(APPEND EM_LINK_FLAGS "--profiling-funcs")
    endif()

    # spdlog needs special defines for single-threaded WASM
    add_compile_definitions(SPDLOG_NO_THREAD_ID SPDLOG_NO_TLS SPDLOG_HEADER_ONLY)

    # Set HTML output suffix for WASM client
    set(CMAKE_EXECUTABLE_SUFFIX ".html")

else()
    # Native build - find packages normally

    # Find packages
    find_package(SDL2 REQUIRED)
    find_package(spdlog REQUIRED)
    find_package(OpenGL REQUIRED)
    find_package(glad CONFIG REQUIRED)
    find_package(glm CONFIG REQUIRED)
    find_package(SDL2_image CONFIG REQUIRED)
    find_package(SDL2_mixer CONFIG REQUIRED)
    find_package(imgui CONFIG REQUIRED)
    # CPU crew AI (CrewNav.h, CrewBrain.h): navmesh + crowd, behaviour trees.
    find_package(recastnavigation CONFIG REQUIRED)
    find_package(behaviortree_cpp CONFIG REQUIRED)
    set(CREW_AI_LIBS
        RecastNavigation::Recast RecastNavigation::Detour
        RecastNavigation::DetourCrowd BT::behaviortree_cpp)
    if(GAMBIT_WITH_GROOT)
        add_compile_definitions(GAMBIT_WITH_GROOT)
    endif()

    # Find ENet library and include directory
    find_path(ENET_INCLUDE_DIR enet/enet.h)
    find_library(ENET_LIBRARY enet)

    if(WIN32 AND ENET_LIBRARY)
        # ENet's sockets and timer on Windows.
        list(APPEND ENET_LIBRARY ws2_32 winmm)
    endif()
    if(ENET_INCLUDE_DIR AND ENET_LIBRARY)
        message(STATUS "Found ENet:")
        message(STATUS "  Include directories: ${ENET_INCLUDE_DIR}")
        message(STATUS "  Libraries: ${ENET_LIBRARY}")
    else()
        message(FATAL_ERROR "ENet library not found")
    endif()

    # libsodium: the host password (transport/PasswordAuth.h). vcpkg gives a
    # CMake config; Homebrew and apt give pkg-config.
    find_package(unofficial-sodium CONFIG QUIET)
    if(TARGET unofficial-sodium::sodium)
        set(SODIUM_LIB unofficial-sodium::sodium)
    else()
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium)
        set(SODIUM_LIB PkgConfig::SODIUM)
    endif()
    message(STATUS "Found libsodium: ${SODIUM_LIB}")

    # Find tmxlite library
    # Try CMake config first (for vcpkg), then pkg-config, then manual search
    find_package(tmxlite CONFIG QUIET)

    if(NOT tmxlite_FOUND)
        # Try pkg-config (for system installations). Not on Windows: vcpkg's
        # pkg-config finds it there too (libsodium brings one along), but then
        # tmxlite.dll is not copied next to the exes and they do not start.
        if(NOT WIN32)
            find_package(PkgConfig QUIET)
        endif()
        if(PkgConfig_FOUND)
            pkg_check_modules(TMXLITE IMPORTED_TARGET tmxlite)
        endif()

        # If pkg-config also failed, manually search for tmxlite (vcpkg fallback)
        if(NOT TMXLITE_FOUND)
            # Find tmxlite dependencies first (needed for manual linking)
            find_package(ZLIB REQUIRED)
            find_package(zstd CONFIG QUIET)

            # Determine which zstd target is available
            if(TARGET zstd::libzstd_shared)
                set(ZSTD_TARGET zstd::libzstd_shared)
            elseif(TARGET zstd::libzstd_static)
                set(ZSTD_TARGET zstd::libzstd_static)
            elseif(TARGET zstd::libzstd)
                set(ZSTD_TARGET zstd::libzstd)
            else()
                message(FATAL_ERROR "zstd library not found")
            endif()

            find_path(TMXLITE_INCLUDE_DIR tmxlite/Map.hpp)
            find_library(TMXLITE_LIBRARY NAMES tmxlite libtmxlite)

            if(TMXLITE_INCLUDE_DIR AND TMXLITE_LIBRARY)
                message(STATUS "Found tmxlite (manual):")
                message(STATUS "  Include: ${TMXLITE_INCLUDE_DIR}")
                message(STATUS "  Library: ${TMXLITE_LIBRARY}")

                # Create imported target
                add_library(tmxlite::tmxlite UNKNOWN IMPORTED)
                set_target_properties(tmxlite::tmxlite PROPERTIES
                    IMPORTED_LOCATION "${TMXLITE_LIBRARY}"
                    INTERFACE_INCLUDE_DIRECTORIES "${TMXLITE_INCLUDE_DIR}"
                )

                # Link tmxlite dependencies
                target_link_libraries(tmxlite::tmxlite INTERFACE ZLIB::ZLIB ${ZSTD_TARGET})

                set(tmxlite_FOUND TRUE)
            else()
                message(FATAL_ERROR "tmxlite library not found")
            endif()
        endif()
    endif()

    # tmxlite dependencies (only needed when using pkg-config)
    if(TARGET PkgConfig::TMXLITE)
        find_package(ZLIB REQUIRED)
        find_package(zstd CONFIG QUIET)
        if(NOT TARGET zstd::libzstd_shared AND NOT TARGET zstd::libzstd_static AND NOT TARGET zstd::libzstd)
            message(FATAL_ERROR "zstd library not found for pkg-config tmxlite")
        endif()
        # Keep compression libraries after tmxlite when linking static archives.
        target_link_libraries(PkgConfig::TMXLITE INTERFACE
            ZLIB::ZLIB
            $<IF:$<TARGET_EXISTS:zstd::libzstd_shared>,zstd::libzstd_shared,$<IF:$<TARGET_EXISTS:zstd::libzstd_static>,zstd::libzstd_static,zstd::libzstd>>
        )
    endif()

endif()

# ============================================
# Native-only targets (Server, Client, HeadlessClient, tests)
# ============================================
if(NOT EMSCRIPTEN)

# Server executable
add_executable(Server
    src/server_main.cpp
    src/Logger.cpp
    src/NetworkServer.cpp
    src/transport/ENetServerTransport.cpp
    src/transport/PasswordAuth.cpp
    src/FileSystem.cpp
    src/NetworkProtocol.cpp
    src/GameLoop.cpp
    src/ServerGameState.cpp
    src/HeroTutorial.cpp
    src/HeroTutorialLessons.cpp
    src/CameraMoment.cpp
    src/CrewPilot.cpp
    src/WadePilot.cpp
    src/JudasPilot.cpp
    src/MilesPilot.cpp
    src/CrewNav.cpp
    src/CrewBrain.cpp
    src/CpuBuilds.cpp
    src/TiledMap.cpp
    src/CollisionSystem.cpp
    src/AnimationController.cpp
    src/AnimationSystem.cpp
    src/AnimationAssetLoader.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/ItemRegistry.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ObjectiveSystem.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/MatchDirector.cpp
    src/RunExit.cpp
)
target_include_directories(Server SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(Server PRIVATE include)
target_link_libraries(Server PRIVATE
    ${SODIUM_LIB}
    ${ENET_LIBRARY}
    SDL2::SDL2
    spdlog::spdlog
    ${CREW_AI_LIBS}
)
# Link tmxlite (CMake config, manual, or pkg-config)
if(tmxlite_FOUND)
    target_link_libraries(Server PRIVATE tmxlite::tmxlite)
elseif(TARGET PkgConfig::TMXLITE)
    target_link_libraries(Server PRIVATE
        PkgConfig::TMXLITE
    )
endif()

# Client executable
add_executable(Client
    src/client_main.cpp
    src/Logger.cpp
    src/NetworkClient.cpp
    src/ClientReconnect.cpp
    src/transport/ENetTransport.cpp
    src/transport/PasswordAuth.cpp
    src/FileSystem.cpp
    src/Window.cpp
    src/GameLoop.cpp
    src/InputSystem.cpp
    src/TitleScreen.cpp
    src/CameraMoment.cpp
    src/NetworkProtocol.cpp
    src/ClientPrediction.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/RemotePlayerInterpolation.cpp
    src/RenderSystem.cpp
    src/TiledMap.cpp
    src/TileRenderer.cpp
    src/PresentationLayer.cpp
    src/CollisionSystem.cpp
    src/CollisionDebugRenderer.cpp
    src/OpenGLUtils.cpp
    src/Texture.cpp
    src/TextureManager.cpp
    src/SpriteRenderer.cpp
    src/AnimationController.cpp
    src/AnimationSystem.cpp
    src/AnimationAssetLoader.cpp
    src/MusicSystem.cpp
    src/HitSounds.cpp
    src/AbilitySounds.cpp
    src/SfxSystem.cpp
    src/MusicDirector.cpp
    src/MusicZoneDebugRenderer.cpp
    src/ObjectiveDebugRenderer.cpp
    src/EnemyInterpolation.cpp
    src/CombatSystem.cpp
    src/CharacterRegistry.cpp
    src/CharacterSelectionState.cpp
    src/MapSelectionState.cpp
    src/DamageNumberSystem.cpp
    src/Effect.cpp
    src/EffectTracker.cpp
    src/UISystem.cpp
    src/RunRecapScreen.cpp
    src/CampLayout.cpp
    src/CampMenu.cpp
    src/CampPick.cpp
    src/CampScene.cpp
    src/LiveHero.cpp
    src/FilmFinish.cpp
    src/LookLab.cpp
    src/HeroArt.cpp
    src/ImageResize.cpp
    src/UiFonts.cpp
    src/HeroesPage.cpp
    src/SoloLaunch.cpp
    src/DirectJoin.cpp
    src/GameStateManager.cpp
    src/Settings.cpp
    src/ItemRegistry.cpp
    src/TestInputReader.cpp
    src/imgui_backends/imgui_impl_sdl2.cpp
    src/imgui_backends/imgui_impl_opengl3.cpp
    # Embedded server mode support (--embedded flag)
    src/transport/InMemoryTransport.cpp
    src/transport/InMemoryServerTransport.cpp
    src/GameSession.cpp
    src/NetworkServer.cpp
    src/ServerGameState.cpp
    src/HeroTutorial.cpp
    src/HeroTutorialLessons.cpp
    src/CrewPilot.cpp
    src/WadePilot.cpp
    src/JudasPilot.cpp
    src/MilesPilot.cpp
    src/CrewNav.cpp
    src/CrewBrain.cpp
    src/CpuBuilds.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/EffectManager.cpp
    src/ObjectiveSystem.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/MatchDirector.cpp
    src/RunExit.cpp
    src/ArenaClient.cpp
    src/ArenaView.cpp
    src/HeroFx.cpp
    src/SpellFx.cpp
    src/MeterLayout.cpp
    src/PlayerProfile.cpp
    src/FogOfWar.cpp
    src/EffectVisuals.cpp
    src/ArenaHud.cpp
    src/CameraMomentClient.cpp
    src/Prompts.cpp
    src/PromptsClient.cpp
    src/HeroTutorialClient.cpp
    src/ArenaCrewHud.cpp
    src/MilesTerminalUi.cpp
    src/WadeTrackerUi.cpp
    src/TerminalClient.cpp
    src/ArenaIntro.cpp
    src/ArenaEnding.cpp
    src/RunEndingClient.cpp
    src/OverworldBroll.cpp
    src/ArenaWorld.cpp
    src/RoomsStudy.cpp
)
target_include_directories(Client SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(Client PRIVATE include)
target_include_directories(Client SYSTEM PRIVATE src/imgui_backends)
# std::async (the overworld b-roll loads on a worker thread)
find_package(Threads REQUIRED)
target_link_libraries(Client PRIVATE
    ${SODIUM_LIB}
    Threads::Threads
    ${ENET_LIBRARY}
    SDL2::SDL2
    spdlog::spdlog
    OpenGL::GL
    glad::glad
    glm::glm
    ${CREW_AI_LIBS}
    imgui::imgui
    $<IF:$<TARGET_EXISTS:SDL2_image::SDL2_image>,SDL2_image::SDL2_image,$<IF:$<TARGET_EXISTS:SDL2_image::SDL2_image-static>,SDL2_image::SDL2_image-static,SDL2_image::SDL2_image>>
    $<IF:$<TARGET_EXISTS:SDL2_mixer::SDL2_mixer>,SDL2_mixer::SDL2_mixer,$<IF:$<TARGET_EXISTS:SDL2_mixer::SDL2_mixer-static>,SDL2_mixer::SDL2_mixer-static,SDL2_mixer::SDL2_mixer>>
)
# Link tmxlite (CMake config, manual, or pkg-config)
if(tmxlite_FOUND)
    target_link_libraries(Client PRIVATE tmxlite::tmxlite)
elseif(TARGET PkgConfig::TMXLITE)
    target_link_libraries(Client PRIVATE
        PkgConfig::TMXLITE
    )
endif()

# Headless Client executable (for testing without graphics)
add_executable(HeadlessClient
    src/headless_client_main.cpp
    src/Logger.cpp
    src/NetworkClient.cpp
    src/transport/ENetTransport.cpp
    src/transport/PasswordAuth.cpp
    src/FileSystem.cpp
    src/MockWindow.cpp
    src/GameLoop.cpp
    src/InputSystem.cpp
    src/TitleScreen.cpp
    src/CameraMoment.cpp
    src/NetworkProtocol.cpp
    src/ClientPrediction.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/RemotePlayerInterpolation.cpp
    src/HeadlessRenderSystem.cpp
    src/HeadlessUISystem.cpp
    src/InputScript.cpp
    src/TiledMap.cpp
    src/CollisionSystem.cpp
    src/AnimationController.cpp
    src/AnimationSystem.cpp
    src/AnimationAssetLoader.cpp
    src/MusicSystem.cpp
    src/MusicDirector.cpp
    src/EnemyInterpolation.cpp
    src/CombatSystem.cpp
    src/CharacterRegistry.cpp
    src/CharacterSelectionState.cpp
    src/MapSelectionState.cpp
    src/EffectTracker.cpp
    src/GameStateManager.cpp
    src/Settings.cpp
    src/ItemRegistry.cpp
)
target_include_directories(HeadlessClient SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(HeadlessClient PRIVATE include tests)
target_link_libraries(HeadlessClient PRIVATE
    ${SODIUM_LIB}
    ${ENET_LIBRARY}
    SDL2::SDL2
    spdlog::spdlog
    $<IF:$<TARGET_EXISTS:SDL2_mixer::SDL2_mixer>,SDL2_mixer::SDL2_mixer,$<IF:$<TARGET_EXISTS:SDL2_mixer::SDL2_mixer-static>,SDL2_mixer::SDL2_mixer-static,SDL2_mixer::SDL2_mixer>>
)
# Link tmxlite for map loading
if(tmxlite_FOUND)
    target_link_libraries(HeadlessClient PRIVATE tmxlite::tmxlite)
elseif(TARGET PkgConfig::TMXLITE)
    target_link_libraries(HeadlessClient PRIVATE
        PkgConfig::TMXLITE
    )
endif()

# Headless match simulator: the real server driven by bot players, no
# window and no sockets. See tests/arena_sim.cpp.
add_executable(ArenaSim
    tests/arena_sim.cpp
    src/Logger.cpp
    src/NetworkServer.cpp
    src/transport/InMemoryServerTransport.cpp
    src/NetworkProtocol.cpp
    src/ServerGameState.cpp
    src/HeroTutorial.cpp
    src/HeroTutorialLessons.cpp
    src/CameraMoment.cpp
    src/CrewPilot.cpp
    src/WadePilot.cpp
    src/JudasPilot.cpp
    src/MilesPilot.cpp
    src/CrewNav.cpp
    src/CrewBrain.cpp
    src/CpuBuilds.cpp
    src/TiledMap.cpp
    src/CollisionSystem.cpp
    src/AnimationController.cpp
    src/AnimationSystem.cpp
    src/AnimationAssetLoader.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/ItemRegistry.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ObjectiveSystem.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/MatchDirector.cpp
    src/RunExit.cpp
)
# The sim's metrics are hand-written printf JSON: a format/argument mismatch
# must not build.
target_compile_options(ArenaSim PRIVATE -Wformat -Werror=format)
target_include_directories(ArenaSim PRIVATE include)
target_link_libraries(ArenaSim PRIVATE SDL2::SDL2 spdlog::spdlog ${CREW_AI_LIBS})
if(tmxlite_FOUND)
    target_link_libraries(ArenaSim PRIVATE tmxlite::tmxlite)
elseif(TARGET PkgConfig::TMXLITE)
    target_link_libraries(ArenaSim PRIVATE
        PkgConfig::TMXLITE
    )
endif()

# The hero tutorials: every rule and button has a lesson, and every lesson
# can be done, on the real server.
add_executable(test_hero_tutorial
    tests/test_hero_tutorial.cpp
    src/Logger.cpp
    src/NetworkServer.cpp
    src/transport/InMemoryServerTransport.cpp
    src/NetworkProtocol.cpp
    src/ServerGameState.cpp
    src/HeroTutorial.cpp
    src/HeroTutorialLessons.cpp
    src/CameraMoment.cpp
    src/CrewPilot.cpp
    src/WadePilot.cpp
    src/JudasPilot.cpp
    src/MilesPilot.cpp
    src/CrewNav.cpp
    src/CrewBrain.cpp
    src/CpuBuilds.cpp
    src/TiledMap.cpp
    src/CollisionSystem.cpp
    src/AnimationController.cpp
    src/AnimationSystem.cpp
    src/AnimationAssetLoader.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/ItemRegistry.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ObjectiveSystem.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/MatchDirector.cpp
    src/RunExit.cpp
)
target_include_directories(test_hero_tutorial PRIVATE include)
target_link_libraries(test_hero_tutorial PRIVATE SDL2::SDL2 spdlog::spdlog ${CREW_AI_LIBS})
if(tmxlite_FOUND)
    target_link_libraries(test_hero_tutorial PRIVATE tmxlite::tmxlite)
elseif(TARGET PkgConfig::TMXLITE)
    target_link_libraries(test_hero_tutorial PRIVATE
        PkgConfig::TMXLITE
    )
endif()
add_test(NAME HeroTutorial COMMAND test_hero_tutorial
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

# Scripted camera moments: timeline, data checks, two viewers in step, input
# held, and the real server holding the fight still.
add_executable(test_camera_moment
    tests/test_camera_moment.cpp
    src/Logger.cpp
    src/NetworkServer.cpp
    src/transport/InMemoryServerTransport.cpp
    src/NetworkProtocol.cpp
    src/ServerGameState.cpp
    src/HeroTutorial.cpp
    src/HeroTutorialLessons.cpp
    src/CameraMoment.cpp
    src/CrewPilot.cpp
    src/WadePilot.cpp
    src/JudasPilot.cpp
    src/MilesPilot.cpp
    src/CrewNav.cpp
    src/CrewBrain.cpp
    src/CpuBuilds.cpp
    src/TiledMap.cpp
    src/CollisionSystem.cpp
    src/AnimationController.cpp
    src/AnimationSystem.cpp
    src/AnimationAssetLoader.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/ItemRegistry.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ObjectiveSystem.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/MatchDirector.cpp
    src/RunExit.cpp
)
target_include_directories(test_camera_moment PRIVATE include tests)
target_link_libraries(test_camera_moment PRIVATE SDL2::SDL2 spdlog::spdlog ${CREW_AI_LIBS})
if(tmxlite_FOUND)
    target_link_libraries(test_camera_moment PRIVATE tmxlite::tmxlite)
elseif(TARGET PkgConfig::TMXLITE)
    target_link_libraries(test_camera_moment PRIVATE PkgConfig::TMXLITE)
endif()
add_test(NAME CameraMoment COMMAND test_camera_moment
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

# The dungeon exit: who triggers the ending, its timeline, a late joiner and
# the return to the lobby, on the real server.
add_executable(test_run_exit
    tests/test_run_exit.cpp
    src/Logger.cpp
    src/NetworkServer.cpp
    src/transport/InMemoryServerTransport.cpp
    src/NetworkProtocol.cpp
    src/ServerGameState.cpp
    src/HeroTutorial.cpp
    src/HeroTutorialLessons.cpp
    src/CameraMoment.cpp
    src/CrewPilot.cpp
    src/WadePilot.cpp
    src/JudasPilot.cpp
    src/MilesPilot.cpp
    src/CrewNav.cpp
    src/CrewBrain.cpp
    src/CpuBuilds.cpp
    src/TiledMap.cpp
    src/CollisionSystem.cpp
    src/AnimationController.cpp
    src/AnimationSystem.cpp
    src/AnimationAssetLoader.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/ItemRegistry.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ObjectiveSystem.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/MatchDirector.cpp
    src/RunExit.cpp
)
target_include_directories(test_run_exit PRIVATE include tests)
target_link_libraries(test_run_exit PRIVATE SDL2::SDL2 spdlog::spdlog ${CREW_AI_LIBS})
if(tmxlite_FOUND)
    target_link_libraries(test_run_exit PRIVATE tmxlite::tmxlite)
elseif(TARGET PkgConfig::TMXLITE)
    target_link_libraries(test_run_exit PRIVATE PkgConfig::TMXLITE)
endif()
add_test(NAME RunExit COMMAND test_run_exit
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

# Bad messages: random, cut-short and extreme client messages of every type
# at the real server, and the debug-command lock.
add_executable(test_bad_messages
    tests/test_bad_messages.cpp
    src/Logger.cpp
    src/NetworkServer.cpp
    src/transport/InMemoryServerTransport.cpp
    src/NetworkProtocol.cpp
    src/ServerGameState.cpp
    src/HeroTutorial.cpp
    src/HeroTutorialLessons.cpp
    src/CameraMoment.cpp
    src/CrewPilot.cpp
    src/WadePilot.cpp
    src/JudasPilot.cpp
    src/MilesPilot.cpp
    src/CrewNav.cpp
    src/CrewBrain.cpp
    src/CpuBuilds.cpp
    src/TiledMap.cpp
    src/CollisionSystem.cpp
    src/AnimationController.cpp
    src/AnimationSystem.cpp
    src/AnimationAssetLoader.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/ItemRegistry.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ObjectiveSystem.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/MatchDirector.cpp
    src/RunExit.cpp
)
target_include_directories(test_bad_messages PRIVATE include tests)
target_link_libraries(test_bad_messages PRIVATE SDL2::SDL2 spdlog::spdlog ${CREW_AI_LIBS})
if(tmxlite_FOUND)
    target_link_libraries(test_bad_messages PRIVATE tmxlite::tmxlite)
elseif(TARGET PkgConfig::TMXLITE)
    target_link_libraries(test_bad_messages PRIVATE PkgConfig::TMXLITE)
endif()
add_test(NAME BadMessages COMMAND test_bad_messages
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

# Boss 1's door: the reveal rule, and the real server playing it once.
add_executable(test_boss_reveal
    tests/test_boss_reveal.cpp
    src/Logger.cpp
    src/NetworkServer.cpp
    src/transport/InMemoryServerTransport.cpp
    src/NetworkProtocol.cpp
    src/ServerGameState.cpp
    src/HeroTutorial.cpp
    src/HeroTutorialLessons.cpp
    src/CameraMoment.cpp
    src/CrewPilot.cpp
    src/WadePilot.cpp
    src/JudasPilot.cpp
    src/MilesPilot.cpp
    src/CrewNav.cpp
    src/CrewBrain.cpp
    src/CpuBuilds.cpp
    src/TiledMap.cpp
    src/CollisionSystem.cpp
    src/AnimationController.cpp
    src/AnimationSystem.cpp
    src/AnimationAssetLoader.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/ItemRegistry.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ObjectiveSystem.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/MatchDirector.cpp
    src/RunExit.cpp
)
target_include_directories(test_boss_reveal PRIVATE include tests)
target_link_libraries(test_boss_reveal PRIVATE SDL2::SDL2 spdlog::spdlog ${CREW_AI_LIBS})
if(tmxlite_FOUND)
    target_link_libraries(test_boss_reveal PRIVATE tmxlite::tmxlite)
elseif(TARGET PkgConfig::TMXLITE)
    target_link_libraries(test_boss_reveal PRIVATE PkgConfig::TMXLITE)
endif()
add_test(NAME BossReveal COMMAND test_boss_reveal
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})


# Enable testing
enable_testing()

# Test executables
add_executable(test_player
    tests/test_player.cpp
    src/Logger.cpp
    src/NetworkProtocol.cpp
    src/CollisionSystem.cpp
    src/AnimationController.cpp
    src/AnimationSystem.cpp
    src/AnimationAssetLoader.cpp
)
target_include_directories(test_player SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_player PRIVATE include tests)
target_link_libraries(test_player PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_network_protocol
    tests/test_network_protocol.cpp
    src/Logger.cpp
    src/NetworkProtocol.cpp
)
target_include_directories(test_network_protocol SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_network_protocol PRIVATE include tests)
target_link_libraries(test_network_protocol PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_reconnect
    tests/test_reconnect.cpp
    src/Logger.cpp
    src/NetworkProtocol.cpp
    src/NetworkClient.cpp
    src/ClientReconnect.cpp
)
target_include_directories(test_reconnect SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_reconnect PRIVATE include tests)
target_link_libraries(test_reconnect PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_meter_book
    tests/test_meter_book.cpp
    src/Logger.cpp
    src/NetworkProtocol.cpp
)
target_include_directories(test_meter_book SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_meter_book PRIVATE include tests)
target_link_libraries(test_meter_book PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_eventbus
    tests/test_eventbus.cpp
    src/Logger.cpp
    src/GameLoop.cpp
    src/NetworkProtocol.cpp
)
target_include_directories(test_eventbus SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_eventbus PRIVATE include tests)
target_link_libraries(test_eventbus PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_inputsystem
    tests/test_inputsystem.cpp
    src/Logger.cpp
    src/InputSystem.cpp
    src/CharacterSelectionState.cpp
    src/TitleScreen.cpp
    src/CameraMoment.cpp
    src/GameLoop.cpp
    src/NetworkProtocol.cpp
    src/GameStateManager.cpp
    src/AnimationController.cpp
    src/AnimationSystem.cpp
    src/AnimationAssetLoader.cpp
)
target_include_directories(test_inputsystem SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_inputsystem PRIVATE include tests)
target_link_libraries(test_inputsystem PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_remote_player_interpolation
    tests/test_remote_player_interpolation.cpp
    src/Logger.cpp
    src/NetworkProtocol.cpp
    src/RemotePlayerInterpolation.cpp
    src/AnimationController.cpp
    src/AnimationSystem.cpp
    src/AnimationAssetLoader.cpp
)
target_include_directories(test_remote_player_interpolation SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_remote_player_interpolation PRIVATE include tests)
target_link_libraries(test_remote_player_interpolation PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_client_prediction
    tests/test_client_prediction.cpp
    src/Logger.cpp
    src/NetworkProtocol.cpp
    src/ClientPrediction.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/NetworkClient.cpp
    src/transport/ENetTransport.cpp
    src/transport/PasswordAuth.cpp
    src/CollisionSystem.cpp
    src/AnimationController.cpp
    src/AnimationSystem.cpp
    src/AnimationAssetLoader.cpp
    src/CharacterSelectionState.cpp
    src/MapSelectionState.cpp
    src/CharacterRegistry.cpp
    src/GameStateManager.cpp
)
target_include_directories(test_client_prediction SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_client_prediction PRIVATE include tests)
target_link_libraries(test_client_prediction PRIVATE
    ${SODIUM_LIB}
    ${ENET_LIBRARY}
    spdlog::spdlog
    SDL2::SDL2
)

add_executable(test_lifeline_anchors
    tests/test_lifeline_anchors.cpp
    src/CollisionSystem.cpp
)
target_include_directories(test_lifeline_anchors PRIVATE include)

add_executable(test_collision
    tests/test_collision.cpp
    src/Logger.cpp
    src/CollisionSystem.cpp
    src/NetworkProtocol.cpp
)
target_include_directories(test_collision SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_collision PRIVATE include tests)
target_link_libraries(test_collision PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_h4_followups
    tests/test_h4_followups.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_h4_followups PRIVATE include tests)
target_link_libraries(test_h4_followups PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_camera_fog
    tests/test_camera_fog.cpp
    src/FogOfWar.cpp
)
target_include_directories(test_camera_fog PRIVATE include tests)

add_executable(test_music_zone
    tests/test_music_zone.cpp
    src/Logger.cpp
)
target_include_directories(test_music_zone PRIVATE include tests)
target_link_libraries(test_music_zone PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_music_system
    tests/test_music_system.cpp
    src/Logger.cpp
)
target_include_directories(test_music_system PRIVATE include tests)
target_link_libraries(test_music_system PRIVATE spdlog::spdlog SDL2::SDL2 $<IF:$<TARGET_EXISTS:SDL2_mixer::SDL2_mixer>,SDL2_mixer::SDL2_mixer,$<IF:$<TARGET_EXISTS:SDL2_mixer::SDL2_mixer-static>,SDL2_mixer::SDL2_mixer-static,SDL2_mixer::SDL2_mixer>>)

add_executable(test_animation_controller
    tests/test_animation_controller.cpp
    src/Logger.cpp
    src/AnimationController.cpp
    src/AnimationSystem.cpp
    src/AnimationAssetLoader.cpp
    src/NetworkProtocol.cpp
)
target_include_directories(test_animation_controller SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_animation_controller PRIVATE include tests)
target_link_libraries(test_animation_controller PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_animation_system
    tests/test_animation_system.cpp
    src/Logger.cpp
    src/AnimationController.cpp
    src/AnimationSystem.cpp
    src/AnimationAssetLoader.cpp
    src/NetworkProtocol.cpp
)
target_include_directories(test_animation_system SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_animation_system PRIVATE include tests)
target_link_libraries(test_animation_system PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_gameloop
    tests/test_gameloop.cpp
    src/Logger.cpp
    src/GameLoop.cpp
    src/NetworkProtocol.cpp
)
target_include_directories(test_gameloop SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_gameloop PRIVATE include tests)
target_link_libraries(test_gameloop PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_auto_attack
    tests/test_auto_attack.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_auto_attack PRIVATE include tests)
target_link_libraries(test_auto_attack PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_wade_kit
    tests/test_wade_kit.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_wade_kit PRIVATE include tests)
target_link_libraries(test_wade_kit PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_judas_kit
    tests/test_judas_kit.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/JudasPilot.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_judas_kit PRIVATE include tests)
target_link_libraries(test_judas_kit PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_valthor_kit
    tests/test_valthor_kit.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_valthor_kit PRIVATE include tests)
target_link_libraries(test_valthor_kit PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_miles_kit
    tests/test_miles_kit.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/MilesPilot.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_miles_kit PRIVATE include tests)
target_link_libraries(test_miles_kit PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_miles_terminal
    tests/test_miles_terminal.cpp
    src/Logger.cpp
    src/MilesTerminal.cpp
    src/NetworkProtocol.cpp
    src/TerminalClient.cpp
)
target_include_directories(test_miles_terminal PRIVATE include tests)
target_link_libraries(test_miles_terminal PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_infusions
    tests/test_infusions.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_infusions PRIVATE include tests)
target_link_libraries(test_infusions PRIVATE spdlog::spdlog SDL2::SDL2)

# Signature talents (G5, #127): one tier-3 option per tree per archetype.
add_executable(test_signature_talents
    tests/test_signature_talents.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
    src/NetworkProtocol.cpp
)
target_include_directories(test_signature_talents SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_signature_talents PRIVATE include tests)
target_link_libraries(test_signature_talents PRIVATE spdlog::spdlog SDL2::SDL2)

# CPU builds (H3, #123): build choice and the slotting policy.
add_executable(test_cpu_builds
    tests/test_cpu_builds.cpp
    src/CpuBuilds.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
    src/NetworkProtocol.cpp
)
target_include_directories(test_cpu_builds SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_cpu_builds PRIVATE include tests)
target_link_libraries(test_cpu_builds PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_health_ledger
    tests/test_health_ledger.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_health_ledger PRIVATE include tests)
target_link_libraries(test_health_ledger PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_enemy_wound
    tests/test_enemy_wound.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_enemy_wound PRIVATE include tests)
target_link_libraries(test_enemy_wound PRIVATE spdlog::spdlog SDL2::SDL2)

# Instance 0 tuning: the pylon's charged pulse, the Juggernaut's Overdrive.
add_executable(test_instance_tuning
    tests/test_instance_tuning.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_instance_tuning PRIVATE include tests)
target_link_libraries(test_instance_tuning PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_effect_reentrancy
    tests/test_effect_reentrancy.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_effect_reentrancy PRIVATE include tests)
target_link_libraries(test_effect_reentrancy PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_damage_prevented
    tests/test_damage_prevented.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_damage_prevented PRIVATE include tests)
target_link_libraries(test_damage_prevented PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_threat
    tests/test_threat.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_threat PRIVATE include tests)
target_link_libraries(test_threat PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_setup_credit
    tests/test_setup_credit.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_setup_credit PRIVATE include tests)
target_link_libraries(test_setup_credit PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_zephyr_kit
    tests/test_zephyr_kit.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_zephyr_kit PRIVATE include tests)
target_link_libraries(test_zephyr_kit PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_character_swap
    tests/test_character_swap.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
    src/MatchDirector.cpp
    src/RunExit.cpp
)
target_include_directories(test_character_swap PRIVATE include tests)
target_link_libraries(test_character_swap PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_admin_start
    tests/test_admin_start.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
    src/MatchDirector.cpp
    src/RunExit.cpp
    src/NetworkProtocol.cpp
)
target_include_directories(test_admin_start PRIVATE include tests)
target_link_libraries(test_admin_start PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_isaac_kit
    tests/test_isaac_kit.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_isaac_kit PRIVATE include tests)
target_link_libraries(test_isaac_kit PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_mina_kit
    tests/test_mina_kit.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/NetworkProtocol.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_mina_kit PRIVATE include tests)
target_link_libraries(test_mina_kit PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_headless_movement
    tests/test_headless_movement.cpp
    src/Logger.cpp
    src/NetworkClient.cpp
    src/transport/ENetTransport.cpp
    src/transport/PasswordAuth.cpp
    src/FileSystem.cpp
    src/MockWindow.cpp
    src/GameLoop.cpp
    src/InputSystem.cpp
    src/TitleScreen.cpp
    src/CameraMoment.cpp
    src/NetworkProtocol.cpp
    src/ClientPrediction.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/RemotePlayerInterpolation.cpp
    src/HeadlessRenderSystem.cpp
    src/HeadlessUISystem.cpp
    src/InputScript.cpp
    src/TiledMap.cpp
    src/CollisionSystem.cpp
    src/AnimationController.cpp
    src/AnimationSystem.cpp
    src/AnimationAssetLoader.cpp
    src/MusicSystem.cpp
    src/MusicDirector.cpp
    src/EnemyInterpolation.cpp
    src/CombatSystem.cpp
    src/CharacterRegistry.cpp
    src/CharacterSelectionState.cpp
    src/MapSelectionState.cpp
    src/EffectTracker.cpp
    src/GameStateManager.cpp
    src/Settings.cpp
    src/ItemRegistry.cpp
)
target_include_directories(test_headless_movement SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_headless_movement PRIVATE include tests)
target_link_libraries(test_headless_movement PRIVATE
    ${SODIUM_LIB}
    ${ENET_LIBRARY}
    SDL2::SDL2
    spdlog::spdlog
    $<IF:$<TARGET_EXISTS:SDL2_mixer::SDL2_mixer>,SDL2_mixer::SDL2_mixer,$<IF:$<TARGET_EXISTS:SDL2_mixer::SDL2_mixer-static>,SDL2_mixer::SDL2_mixer-static,SDL2_mixer::SDL2_mixer>>
)
# Link tmxlite for map loading
if(tmxlite_FOUND)
    target_link_libraries(test_headless_movement PRIVATE tmxlite::tmxlite)
elseif(TARGET PkgConfig::TMXLITE)
    target_link_libraries(test_headless_movement PRIVATE
        PkgConfig::TMXLITE
    )
endif()

# The designer's music rules: which playlist plays when (no audio needed).
add_executable(test_music_director
    tests/test_music_director.cpp
    src/MusicDirector.cpp
)
target_include_directories(test_music_director PRIVATE include tests)

# The title screen's press rules and prompt (no window needed).
add_executable(test_title_screen
    tests/test_title_screen.cpp
    src/TitleScreen.cpp
)
target_include_directories(test_title_screen PRIVATE include tests)
target_link_libraries(test_title_screen PRIVATE SDL2::SDL2)

# Hit sound rules: which hits sound, how loud, where they pan.
add_executable(test_hit_sounds
    tests/test_hit_sounds.cpp
    src/HitSounds.cpp
)
target_include_directories(test_hit_sounds PRIVATE include tests)

# Ability cast sounds: shape and tint from a cast's events.
add_executable(test_ability_sounds
    tests/test_ability_sounds.cpp
    src/AbilitySounds.cpp
)
target_include_directories(test_ability_sounds PRIVATE include tests)

# Sound audit tool: replays an ArenaSim --sfx-log through the sound rules.
add_executable(SfxAudit
    tools/sfx/sfx_audit.cpp
    src/AbilitySounds.cpp
    src/HitSounds.cpp
)
target_include_directories(SfxAudit PRIVATE include)

# Audio settings: slider curve, master x channel, mute, clamped file.
add_executable(test_settings
    tests/test_settings.cpp
    src/Settings.cpp
    src/Logger.cpp
)
target_include_directories(test_settings PRIVATE include tests)
target_link_libraries(test_settings PRIVATE spdlog::spdlog)

# The Direct host address: what parses, what is turned away (no network).
# Full screen: the picture is centred, never stretched, and the mouse maps
# back to it (include/Letterbox.h). No window needed.
add_executable(test_letterbox tests/test_letterbox.cpp)
target_include_directories(test_letterbox PRIVATE include tests)
add_test(NAME Letterbox COMMAND test_letterbox)

add_executable(test_host_address tests/test_host_address.cpp)
target_include_directories(test_host_address PRIVATE include tests)
add_test(NAME HostAddress COMMAND test_host_address)

# Direct's attempt on the saved host (a thread over the loopback).
add_executable(test_direct_join
    tests/test_direct_join.cpp
    src/DirectJoin.cpp
    src/transport/ENetTransport.cpp
    src/transport/ENetServerTransport.cpp
    src/transport/PasswordAuth.cpp
    src/Logger.cpp
)
target_include_directories(test_direct_join SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_direct_join PRIVATE include tests)
target_link_libraries(test_direct_join PRIVATE ${SODIUM_LIB} spdlog::spdlog ${ENET_LIBRARY})
add_test(NAME DirectJoin COMMAND test_direct_join)

add_executable(test_loading_keepalive
    tests/test_loading_keepalive.cpp
    src/transport/ENetTransport.cpp
    src/transport/ENetServerTransport.cpp
    src/transport/PasswordAuth.cpp
    src/Logger.cpp
)
target_include_directories(test_loading_keepalive SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_loading_keepalive PRIVATE include tests)
target_link_libraries(test_loading_keepalive PRIVATE ${SODIUM_LIB} spdlog::spdlog ${ENET_LIBRARY})
add_test(NAME LoadingKeepAlive COMMAND test_loading_keepalive)

# The host password over real ENet connections (tests/test_host_password.cpp).
add_executable(test_host_password
    tests/test_host_password.cpp
    src/DirectJoin.cpp
    src/Logger.cpp
    src/transport/ENetTransport.cpp
    src/transport/ENetServerTransport.cpp
    src/transport/PasswordAuth.cpp
)
target_include_directories(test_host_password SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_host_password PRIVATE include tests)
target_link_libraries(test_host_password PRIVATE ${SODIUM_LIB} spdlog::spdlog ${ENET_LIBRARY} Threads::Threads)
add_test(NAME HostPassword COMMAND test_host_password)

# The first instance (docs/design/INSTANCE_0.md) as the engine loads it
add_executable(test_instance_map
    tests/test_instance_map.cpp
    src/Logger.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/TiledMap.cpp
    src/CollisionSystem.cpp
)
target_include_directories(test_instance_map PRIVATE include tests)
target_link_libraries(test_instance_map PRIVATE spdlog::spdlog SDL2::SDL2)
if(tmxlite_FOUND)
    target_link_libraries(test_instance_map PRIVATE tmxlite::tmxlite)
elseif(TARGET PkgConfig::TMXLITE)
    target_link_libraries(test_instance_map PRIVATE PkgConfig::TMXLITE)
endif()

# Register tests with CTest
add_test(NAME PlayerMovement COMMAND test_player)
add_test(NAME NetworkProtocol COMMAND test_network_protocol)
add_test(NAME Reconnect COMMAND test_reconnect)
add_test(NAME MeterBook COMMAND test_meter_book)
add_executable(test_meter_layout
    tests/test_meter_layout.cpp
    src/MeterLayout.cpp
    src/Logger.cpp
    src/NetworkProtocol.cpp
)
target_include_directories(test_meter_layout SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_meter_layout PRIVATE include tests)
target_link_libraries(test_meter_layout PRIVATE spdlog::spdlog SDL2::SDL2)
add_test(NAME MeterLayout COMMAND test_meter_layout)

# The player's save: round trip, missing, corrupt, version (no window).
add_executable(test_player_profile
    tests/test_player_profile.cpp
    src/PlayerProfile.cpp
    src/MeterLayout.cpp
    src/Logger.cpp
    src/NetworkProtocol.cpp
)
target_include_directories(test_player_profile SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_player_profile PRIVATE include tests)
target_link_libraries(test_player_profile PRIVATE spdlog::spdlog SDL2::SDL2)
add_test(NAME PlayerProfile COMMAND test_player_profile)
add_test(NAME EventBus COMMAND test_eventbus)
add_test(NAME InputSystem COMMAND test_inputsystem)
add_test(NAME RemotePlayerInterpolation COMMAND test_remote_player_interpolation)
add_test(NAME ClientPrediction COMMAND test_client_prediction)
add_test(NAME CollisionSystem COMMAND test_collision)
add_test(NAME H4FollowUps COMMAND test_h4_followups)
add_executable(test_arena_minimap tests/test_arena_minimap.cpp)
target_include_directories(test_arena_minimap PRIVATE include)
add_test(NAME ArenaMinimap COMMAND test_arena_minimap)

# Crew clarity cues on the client (issue #89, lane D)
add_executable(test_crew_clarity
    tests/test_crew_clarity.cpp
    src/ArenaClient.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/Effect.cpp
    src/Logger.cpp
    src/NetworkProtocol.cpp
)
target_include_directories(test_crew_clarity PRIVATE include tests)
target_link_libraries(test_crew_clarity PRIVATE spdlog::spdlog SDL2::SDL2)
add_test(NAME CrewClarity COMMAND test_crew_clarity)

add_executable(test_crew_spacing
    tests/test_crew_spacing.cpp
    src/AnimationController.cpp
    src/Logger.cpp
)
target_include_directories(test_crew_spacing PRIVATE include tests)
target_link_libraries(test_crew_spacing PRIVATE spdlog::spdlog SDL2::SDL2)
add_test(NAME CrewSpacing COMMAND test_crew_spacing)

# What is drawn on the ground is what hits (Ground.h).
add_executable(test_ground tests/test_ground.cpp)
target_include_directories(test_ground PRIVATE include)
add_test(NAME Ground COMMAND test_ground)

# Wade's punch trails against the baked art
add_executable(test_punch_fx tests/test_punch_fx.cpp)
target_include_directories(test_punch_fx PRIVATE include)
add_test(NAME PunchFx COMMAND test_punch_fx)

# The crew steps out of telegraphs (CrewBrain::dodge).
add_executable(test_crew_dodge
    tests/test_crew_dodge.cpp
    src/CrewBrain.cpp
    src/CrewNav.cpp
    src/CollisionSystem.cpp
    src/ObjectiveSystem.cpp
    src/EffectManager.cpp
    src/Effect.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AnimationController.cpp
    src/Logger.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/MilesTerminal.cpp
    src/NetworkProtocol.cpp
    src/Infusions.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/ItemRegistry.cpp
)
target_include_directories(test_crew_dodge PRIVATE include tests)
target_link_libraries(test_crew_dodge PRIVATE spdlog::spdlog SDL2::SDL2 ${CREW_AI_LIBS})
add_test(NAME CrewDodge COMMAND test_crew_dodge
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})


# Wade's CPU pilot: its main decisions (WadePilot).
add_executable(test_wade_pilot
    tests/test_wade_pilot.cpp
    src/WadePilot.cpp
    src/JudasPilot.cpp
    src/MilesPilot.cpp
    src/MilesTerminal.cpp
    src/CrewBrain.cpp
    src/CrewNav.cpp
    src/CollisionSystem.cpp
    src/ObjectiveSystem.cpp
    src/EffectManager.cpp
    src/Effect.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AnimationController.cpp
    src/Logger.cpp
)
target_include_directories(test_wade_pilot PRIVATE include tests)
target_link_libraries(test_wade_pilot PRIVATE spdlog::spdlog SDL2::SDL2 ${CREW_AI_LIBS})
add_test(NAME WadePilot COMMAND test_wade_pilot
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

# Player-facing text (issue #85): keys, placeholders, locale files.
add_executable(test_text
    tests/test_text.cpp
    src/ArenaData.cpp
    src/HeroTutorialLessons.cpp
    src/Prompts.cpp
    src/Text.cpp
    src/Logger.cpp
)
target_include_directories(test_text PRIVATE include tests)
target_link_libraries(test_text PRIVATE spdlog::spdlog SDL2::SDL2)
add_test(NAME Text COMMAND test_text)
# Every Text::fmt call fills exactly its text's placeholders (reads the source).
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME TextCalls COMMAND ${Python3_EXECUTABLE}
             ${CMAKE_SOURCE_DIR}/tests/test_text_calls.py)
endif()

# One-time prompts: data checks, once per player, queue order, holds, the
# seen file and control labels (no window).
add_executable(test_prompts
    tests/test_prompts.cpp
    src/Prompts.cpp
    src/Text.cpp
    src/Logger.cpp
)
target_include_directories(test_prompts PRIVATE include tests)
target_link_libraries(test_prompts PRIVATE spdlog::spdlog SDL2::SDL2)
add_test(NAME Prompts COMMAND test_prompts
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

# Home screen tiles and the Solo with AI decision (no window).
add_executable(test_home_screen
    tests/test_home_screen.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/Logger.cpp
)
target_include_directories(test_home_screen PRIVATE include tests)
target_link_libraries(test_home_screen PRIVATE spdlog::spdlog SDL2::SDL2 imgui::imgui)
add_test(NAME HomeScreen COMMAND test_home_screen
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

# The camp home screen: its files, who sits where, the menu (no window).
add_executable(test_camp_home
    tests/test_camp_home.cpp
    src/ArenaData.cpp
    src/CampLayout.cpp
    src/CampMenu.cpp
    src/CampPick.cpp
    src/CharacterRegistry.cpp
    src/Text.cpp
    src/UiFonts.cpp
    src/Logger.cpp
)
target_include_directories(test_camp_home PRIVATE include tests)
target_link_libraries(test_camp_home PRIVATE spdlog::spdlog SDL2::SDL2 imgui::imgui)
add_test(NAME CampHome COMMAND test_camp_home
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

# Shrinking art without losing its lines (no window).
add_executable(test_image_resize
    tests/test_image_resize.cpp
    src/ImageResize.cpp
)
target_include_directories(test_image_resize PRIVATE include tests)
add_test(NAME ImageResize COMMAND test_image_resize
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

# The lobby's mode list, locks, actions, boxes and navigation (no window).
add_executable(test_lobby_screen
    tests/test_lobby_screen.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/Logger.cpp
)
target_include_directories(test_lobby_screen PRIVATE include tests)
target_link_libraries(test_lobby_screen PRIVATE spdlog::spdlog SDL2::SDL2 imgui::imgui)
add_test(NAME LobbyScreen COMMAND test_lobby_screen
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

# The Heroes page: who is listed, their buttons, the story file, navigation.
add_executable(test_heroes_page
    tests/test_heroes_page.cpp
    src/HeroesPage.cpp
    src/UiFonts.cpp
    src/ArenaData.cpp
    src/CharacterRegistry.cpp
    src/Text.cpp
    src/Logger.cpp
)
target_include_directories(test_heroes_page PRIVATE include tests)
target_link_libraries(test_heroes_page PRIVATE spdlog::spdlog SDL2::SDL2 imgui::imgui)
add_test(NAME HeroesPage COMMAND test_heroes_page
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

add_test(NAME LifelineAnchors COMMAND test_lifeline_anchors)
add_test(NAME CameraAndFogOfWar COMMAND test_camera_fog)
add_test(NAME MusicZone COMMAND test_music_zone)
add_test(NAME MusicSystem COMMAND test_music_system)
add_test(NAME AnimationController COMMAND test_animation_controller)
add_test(NAME AnimationSystem COMMAND test_animation_system)
add_test(NAME GameLoop COMMAND test_gameloop)
add_executable(test_frame_pacer tests/test_frame_pacer.cpp)
target_include_directories(test_frame_pacer PRIVATE include tests)
add_test(NAME FramePacer COMMAND test_frame_pacer)
add_test(NAME AutoAttack COMMAND test_auto_attack)
add_test(NAME WadeKit COMMAND test_wade_kit)
add_test(NAME JudasKit COMMAND test_judas_kit)
add_test(NAME ValthorKit COMMAND test_valthor_kit)
add_test(NAME MilesKit COMMAND test_miles_kit)
add_test(NAME MilesTerminal COMMAND test_miles_terminal)
add_test(NAME Infusions COMMAND test_infusions)
add_test(NAME SignatureTalents COMMAND test_signature_talents)
add_test(NAME CpuBuilds COMMAND test_cpu_builds)
add_test(NAME EnemyWound COMMAND test_enemy_wound)
add_test(NAME InstanceTuning COMMAND test_instance_tuning
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME EffectReentrancy COMMAND test_effect_reentrancy)
add_test(NAME DamagePrevented COMMAND test_damage_prevented)
add_test(NAME HealthLedger COMMAND test_health_ledger)
add_test(NAME Threat COMMAND test_threat)
add_test(NAME SetupCredit COMMAND test_setup_credit)
add_test(NAME ZephyrKit COMMAND test_zephyr_kit)

add_executable(test_match_readiness tests/test_match_readiness.cpp)
target_include_directories(test_match_readiness PRIVATE include)
add_test(NAME MatchReadiness COMMAND test_match_readiness)
add_test(NAME IsaacKit COMMAND test_isaac_kit)
add_test(NAME MinaKit COMMAND test_mina_kit)
add_test(NAME CharacterSwap COMMAND test_character_swap)
add_test(NAME AdminStart COMMAND test_admin_start)
add_test(NAME MusicDirector COMMAND test_music_director)
add_test(NAME TitleScreen COMMAND test_title_screen)
add_test(NAME HitSounds COMMAND test_hit_sounds)
add_test(NAME AbilitySounds COMMAND test_ability_sounds)
add_test(NAME Settings COMMAND test_settings)
add_test(NAME InstanceMap COMMAND test_instance_map)
set_tests_properties(InstanceMap PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

# The live lobby with server-owned CPU teammates and every playable kit.
# The instance route with the CPU crew (docs/design/SIM_METRICS.md): it has to
# run every pull and print the report.
add_test(NAME InstanceRoute COMMAND ArenaSim --instance --brain --seed 3)
set_tests_properties(InstanceRoute PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    PASS_REGULAR_EXPRESSION "play signals"
    FAIL_REGULAR_EXPRESSION "LEDGER OUT OF BALANCE")
# The crew walks the whole instance on foot (path finder, no teleports),
# crash site to the last boss room: fails on a dead end, a stuck walk, a
# door that never opens or a spawn nobody can reach. God mode: the route
# is checked, not the difficulty (a wipe would end the walk early).
add_test(NAME InstanceWalk COMMAND ArenaSim --instance --brain --walk --god --seed 1)
set_tests_properties(InstanceWalk PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    PASS_REGULAR_EXPRESSION "reached the last boss room"
    FAIL_REGULAR_EXPRESSION "DEAD END|: STUCK|walk to [^\n]*TIMED OUT|LEDGER OUT OF BALANCE")
add_test(NAME ManagedCrew COMMAND ArenaSim --check-crew)
add_test(NAME RoleAwareCrew COMMAND ArenaSim --check-roles)
add_test(NAME RejoinMidPull COMMAND ArenaSim --check-rejoin)
set_tests_properties(ManagedCrew RoleAwareCrew RejoinMidPull PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

# Explicit configure-time opt-in for externally managed server tests.
include(cmake/ServerIntegrationTests.cmake)

# The zipped Windows tester build: one target, used by CI too.
include(cmake/WindowsZip.cmake)

# Enable code coverage for test targets
if(ENABLE_COVERAGE)
    target_compile_options(test_player PRIVATE --coverage)
    target_link_options(test_player PRIVATE --coverage)
    target_compile_options(test_network_protocol PRIVATE --coverage)
    target_link_options(test_network_protocol PRIVATE --coverage)
    target_compile_options(test_eventbus PRIVATE --coverage)
    target_link_options(test_eventbus PRIVATE --coverage)
    target_compile_options(test_inputsystem PRIVATE --coverage)
    target_link_options(test_inputsystem PRIVATE --coverage)
    target_compile_options(test_remote_player_interpolation PRIVATE --coverage)
    target_link_options(test_remote_player_interpolation PRIVATE --coverage)
    target_compile_options(test_client_prediction PRIVATE --coverage)
    target_link_options(test_client_prediction PRIVATE --coverage)
    target_compile_options(test_collision PRIVATE --coverage)
    target_link_options(test_collision PRIVATE --coverage)
    target_compile_options(test_music_zone PRIVATE --coverage)
    target_link_options(test_music_zone PRIVATE --coverage)
    target_compile_options(test_music_system PRIVATE --coverage)
    target_link_options(test_music_system PRIVATE --coverage)
    target_compile_options(test_animation_controller PRIVATE --coverage)
    target_link_options(test_animation_controller PRIVATE --coverage)
    target_compile_options(test_animation_system PRIVATE --coverage)
    target_link_options(test_animation_system PRIVATE --coverage)
    target_compile_options(test_gameloop PRIVATE --coverage)
    target_link_options(test_gameloop PRIVATE --coverage)
endif()

endif() # NOT EMSCRIPTEN (end of native-only targets)

# ============================================
# WASM-only targets (WasmClient)
# ============================================
if(EMSCRIPTEN)

# Fetch dependencies not available as Emscripten ports
include(FetchContent)

# tmxlite - tile map library (URL download avoids git sandbox issues)
FetchContent_Declare(
    tmxlite
    URL https://github.com/fallahn/tmxlite/archive/refs/tags/v1.4.4.tar.gz
    SOURCE_SUBDIR tmxlite
)

# spdlog - logging (header-only for WASM, avoids fmt dependency issues)
FetchContent_Declare(
    spdlog
    URL https://github.com/gabime/spdlog/archive/refs/tags/v1.14.1.tar.gz
)

# imgui - UI library (no CMakeLists.txt, just source files)
FetchContent_Declare(
    imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.91.9.tar.gz
)

# glm - math library (header-only)
FetchContent_Declare(
    glm
    URL https://github.com/g-truc/glm/archive/refs/tags/1.0.1.tar.gz
)

# Only build tmxlite via CMake (it has a proper CMakeLists.txt)
set(TMXLITE_STATIC_LIB TRUE CACHE BOOL "" FORCE)
# tmxlite 1.4.4 asks for a CMake minimum below 3.5, which CMake 4 refuses.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
FetchContent_MakeAvailable(tmxlite)

# Populate spdlog, imgui, and glm without running their CMakeLists.txt
# (spdlog requires pthreads which isn't available in WASM; imgui has no CMakeLists.txt)
FetchContent_Populate(spdlog)
FetchContent_Populate(imgui)
FetchContent_Populate(glm)

# CPU crew AI: Recast/Detour and BehaviorTree.CPP, built from source.
# BehaviorTree.CPP throws on a bad tree; the WASM build does not catch, so a
# broken tree file aborts (fail fast). No Groot2 publisher in the browser.
FetchContent_Declare(
    recastnavigation
    URL https://github.com/recastnavigation/recastnavigation/archive/refs/tags/v1.6.0.tar.gz
)
set(RECASTNAVIGATION_DEMO OFF CACHE BOOL "" FORCE)
set(RECASTNAVIGATION_TESTS OFF CACHE BOOL "" FORCE)
set(RECASTNAVIGATION_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(recastnavigation)
# Keep this the same version as vcpkg's behaviortree-cpp (native): 4.7.0
# rejected Isaac.xml's "kindleHere * 1.05 >= kindleBest" (arithmetic mixed
# with a comparison), the CrewBrain constructor threw, and the browser froze.
FetchContent_Declare(
    behaviortree_cpp
    URL https://github.com/BehaviorTree/BehaviorTree.CPP/archive/refs/tags/4.11.1.tar.gz
)
set(BTCPP_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BTCPP_GROOT_INTERFACE OFF CACHE BOOL "" FORCE)
set(BTCPP_SQLITE_LOGGING OFF CACHE BOOL "" FORCE)
set(BTCPP_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BTCPP_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(BTCPP_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
# Its own unit tests follow BUILD_TESTING (they need GTest); we never use it.
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(behaviortree_cpp)
# Its bundled minicoro includes <emscripten/fiber.h> inside extern "C",
# which current Emscripten rejects (em_asm.h declares C++ templates).
# Including the header first, in C++ linkage, makes that later include a
# no-op (#pragma once). Upstream still does this as of 4.11.1.
target_compile_options(behaviortree_cpp PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include emscripten/fiber.h>")

# Create header-only spdlog target for WASM
add_library(spdlog_wasm INTERFACE)
target_include_directories(spdlog_wasm INTERFACE ${spdlog_SOURCE_DIR}/include)

# Create header-only glm target for WASM
add_library(glm_wasm INTERFACE)
target_include_directories(glm_wasm INTERFACE ${glm_SOURCE_DIR})

# Build imgui as a static library
add_library(imgui_wasm STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
)
target_include_directories(imgui_wasm PUBLIC ${imgui_SOURCE_DIR})
target_compile_options(imgui_wasm PRIVATE ${EM_COMPILE_FLAGS})
# WebGL2 has no glDrawElementsBaseVertex, so the GL3 backend cannot set
# RendererHasVtxOffset and any draw list over 65535 vertices aborts with
# 16-bit indices (the world view does, once the intro fades in). WebGL2
# draws 32-bit indices natively. PUBLIC: every TU must agree on ImDrawIdx.
target_compile_definitions(imgui_wasm PUBLIC "ImDrawIdx=unsigned int")

# Shared source files for WASM client (same as Client but without ENet)
set(WASM_CLIENT_SOURCES
    src/wasm_client_main.cpp
    src/Logger.cpp
    src/NetworkClient.cpp
    src/FileSystem.cpp
    src/Window.cpp
    src/GameLoop.cpp
    src/InputSystem.cpp
    src/TitleScreen.cpp
    src/CameraMoment.cpp
    src/NetworkProtocol.cpp
    src/ClientPrediction.cpp
    src/RemotePlayerInterpolation.cpp
    src/RenderSystem.cpp
    src/TiledMap.cpp
    src/TileRenderer.cpp
    src/PresentationLayer.cpp
    src/CollisionSystem.cpp
    src/CollisionDebugRenderer.cpp
    src/OpenGLUtils.cpp
    src/Texture.cpp
    src/TextureManager.cpp
    src/SpriteRenderer.cpp
    src/AnimationController.cpp
    src/AnimationSystem.cpp
    src/AnimationAssetLoader.cpp
    src/MusicSystem.cpp
    src/HitSounds.cpp
    src/AbilitySounds.cpp
    src/SfxSystem.cpp
    src/MusicDirector.cpp
    src/MusicZoneDebugRenderer.cpp
    src/ObjectiveDebugRenderer.cpp
    src/EnemyInterpolation.cpp
    src/CombatSystem.cpp
    src/CharacterRegistry.cpp
    src/CharacterSelectionState.cpp
    src/MapSelectionState.cpp
    src/DamageNumberSystem.cpp
    src/Effect.cpp
    src/EffectTracker.cpp
    src/UISystem.cpp
    src/RunRecapScreen.cpp
    src/CampLayout.cpp
    src/CampMenu.cpp
    src/CampPick.cpp
    src/CampScene.cpp
    src/LiveHero.cpp
    src/FilmFinish.cpp
    src/HeroArt.cpp
    src/ImageResize.cpp
    src/UiFonts.cpp
    src/HeroesPage.cpp
    src/GameStateManager.cpp
    src/Settings.cpp
    src/ItemRegistry.cpp
    src/imgui_backends/imgui_impl_sdl2.cpp
    src/imgui_backends/imgui_impl_opengl3.cpp
    # Embedded server mode (client + server in same process)
    src/transport/InMemoryTransport.cpp
    src/transport/InMemoryServerTransport.cpp
    src/GameSession.cpp
    src/NetworkServer.cpp
    src/ServerGameState.cpp
    src/HeroTutorial.cpp
    src/HeroTutorialLessons.cpp
    src/CrewPilot.cpp
    src/WadePilot.cpp
    src/JudasPilot.cpp
    src/MilesPilot.cpp
    src/CrewNav.cpp
    src/CrewBrain.cpp
    src/CpuBuilds.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EnemyBoss.cpp
    src/EffectManager.cpp
    src/ObjectiveSystem.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/WadeKit.cpp
    src/JudasKit.cpp
    src/ValthorKit.cpp
    src/MilesKit.cpp
    src/MilesTerminal.cpp
    src/Infusions.cpp
    src/MatchDirector.cpp
    src/RunExit.cpp
    src/ArenaClient.cpp
    src/ArenaView.cpp
    src/HeroFx.cpp
    src/SpellFx.cpp
    src/MeterLayout.cpp
    src/PlayerProfile.cpp
    src/FogOfWar.cpp
    src/EffectVisuals.cpp
    src/ArenaHud.cpp
    src/CameraMomentClient.cpp
    src/Prompts.cpp
    src/PromptsClient.cpp
    src/HeroTutorialClient.cpp
    src/ArenaCrewHud.cpp
    src/MilesTerminalUi.cpp
    src/WadeTrackerUi.cpp
    src/TerminalClient.cpp
    src/ArenaIntro.cpp
    src/ArenaEnding.cpp
    src/RunEndingClient.cpp
    src/OverworldBroll.cpp
    src/ArenaWorld.cpp
    src/RoomsStudy.cpp
)

add_executable(WasmClient ${WASM_CLIENT_SOURCES})
target_include_directories(WasmClient PRIVATE include)
target_include_directories(WasmClient SYSTEM PRIVATE src/imgui_backends)
# tmxlite include path (FetchContent doesn't always propagate from subdirectory)
target_include_directories(WasmClient SYSTEM PRIVATE ${tmxlite_SOURCE_DIR}/tmxlite/include)

# Link fetched libraries
target_link_libraries(WasmClient PRIVATE tmxlite spdlog_wasm imgui_wasm glm_wasm
    Recast Detour DetourCrowd behaviortree_cpp)

# Apply Emscripten flags (split compile vs link)
target_compile_options(WasmClient PRIVATE ${EM_COMPILE_FLAGS})
target_link_options(WasmClient PRIVATE ${EM_LINK_FLAGS})
# Relink when the page shell changes.
set_property(TARGET WasmClient APPEND PROPERTY LINK_DEPENDS
             "${CMAKE_SOURCE_DIR}/web/shell.html"
             "${CMAKE_SOURCE_DIR}/web/idbfs_pre.js")

message(STATUS "WasmClient target configured for Emscripten")
message(STATUS "  Output: WasmClient.html, WasmClient.js, WasmClient.wasm, WasmClient.data")

endif() # EMSCRIPTEN


