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
if(NOT CMAKE_BUILD_TYPE AND NOT ENABLE_COVERAGE)
    add_compile_options(-O2)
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

    if(ENET_INCLUDE_DIR AND ENET_LIBRARY)
        message(STATUS "Found ENet:")
        message(STATUS "  Include directories: ${ENET_INCLUDE_DIR}")
        message(STATUS "  Libraries: ${ENET_LIBRARY}")
    else()
        message(FATAL_ERROR "ENet library not found")
    endif()

    # Find tmxlite library
    # Try CMake config first (for vcpkg), then pkg-config, then manual search
    find_package(tmxlite CONFIG QUIET)

    if(NOT tmxlite_FOUND)
        # Try pkg-config (for system installations)
        find_package(PkgConfig QUIET)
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
    src/FileSystem.cpp
    src/NetworkProtocol.cpp
    src/GameLoop.cpp
    src/ServerGameState.cpp
    src/CrewPilot.cpp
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
    src/ItemRegistry.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ObjectiveSystem.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/MatchDirector.cpp
)
target_include_directories(Server SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(Server PRIVATE include)
target_link_libraries(Server PRIVATE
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
    src/transport/ENetTransport.cpp
    src/FileSystem.cpp
    src/Window.cpp
    src/GameLoop.cpp
    src/InputSystem.cpp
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
    src/CrewPilot.cpp
    src/CrewNav.cpp
    src/CrewBrain.cpp
    src/CpuBuilds.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EffectManager.cpp
    src/ObjectiveSystem.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/MatchDirector.cpp
    src/ArenaClient.cpp
    src/ArenaView.cpp
    src/FogOfWar.cpp
    src/EffectVisuals.cpp
    src/ArenaHud.cpp
    src/ArenaCrewHud.cpp
    src/ArenaIntro.cpp
    src/ArenaWorld.cpp
)
target_include_directories(Client SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(Client PRIVATE include)
target_include_directories(Client SYSTEM PRIVATE src/imgui_backends)
target_link_libraries(Client PRIVATE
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
    src/FileSystem.cpp
    src/MockWindow.cpp
    src/GameLoop.cpp
    src/InputSystem.cpp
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
    src/CrewPilot.cpp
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
    src/ItemRegistry.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ObjectiveSystem.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/MatchDirector.cpp
)
target_include_directories(ArenaSim PRIVATE include)
target_link_libraries(ArenaSim PRIVATE SDL2::SDL2 spdlog::spdlog ${CREW_AI_LIBS})
if(tmxlite_FOUND)
    target_link_libraries(ArenaSim PRIVATE tmxlite::tmxlite)
elseif(TARGET PkgConfig::TMXLITE)
    target_link_libraries(ArenaSim PRIVATE
        PkgConfig::TMXLITE
    )
endif()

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

add_executable(test_wade_kit
    tests/test_wade_kit.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_wade_kit PRIVATE include tests)
target_link_libraries(test_wade_kit PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_auto_attack
    tests/test_auto_attack.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_auto_attack PRIVATE include tests)
target_link_libraries(test_auto_attack PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_infusions
    tests/test_infusions.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_infusions PRIVATE include tests)
target_link_libraries(test_infusions PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_crown
    tests/test_crown.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
    src/NetworkProtocol.cpp
)
target_include_directories(test_crown SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_crown PRIVATE include tests)
target_link_libraries(test_crown PRIVATE spdlog::spdlog SDL2::SDL2)

# Signature talents (G5, #127): one tier-3 option per tree per archetype.
add_executable(test_signature_talents
    tests/test_signature_talents.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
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
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
    src/NetworkProtocol.cpp
)
target_include_directories(test_cpu_builds SYSTEM PRIVATE ${ENET_INCLUDE_DIR})
target_include_directories(test_cpu_builds PRIVATE include tests)
target_link_libraries(test_cpu_builds PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_points_of_interest
    tests/test_points_of_interest.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
    src/MatchDirector.cpp
    src/ObjectiveSystem.cpp
)
target_include_directories(test_points_of_interest PRIVATE include tests)
target_link_libraries(test_points_of_interest PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_roof_turrets
    tests/test_roof_turrets.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
    src/MatchDirector.cpp
    src/ObjectiveSystem.cpp
)
target_include_directories(test_roof_turrets PRIVATE include tests)
target_link_libraries(test_roof_turrets PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_channeler
    tests/test_channeler.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_channeler PRIVATE include tests)
target_link_libraries(test_channeler PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_health_ledger
    tests/test_health_ledger.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_health_ledger PRIVATE include tests)
target_link_libraries(test_health_ledger PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_diver
    tests/test_diver.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_diver PRIVATE include tests)
target_link_libraries(test_diver PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_enemy_wound
    tests/test_enemy_wound.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_enemy_wound PRIVATE include tests)
target_link_libraries(test_enemy_wound PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_warden
    tests/test_warden.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_warden PRIVATE include tests)
target_link_libraries(test_warden PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_h4_questions
    tests/test_h4_questions.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_h4_questions PRIVATE include tests)
target_link_libraries(test_h4_questions PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_threat
    tests/test_threat.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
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
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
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
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_zephyr_kit PRIVATE include tests)
target_link_libraries(test_zephyr_kit PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_camping
    tests/test_camping.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
    src/MatchDirector.cpp
    src/ObjectiveSystem.cpp
)
target_include_directories(test_camping PRIVATE include tests)
target_link_libraries(test_camping PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_character_swap
    tests/test_character_swap.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
    src/MatchDirector.cpp
)
target_include_directories(test_character_swap PRIVATE include tests)
target_link_libraries(test_character_swap PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_nolan_kit
    tests/test_nolan_kit.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_nolan_kit PRIVATE include tests)
target_link_libraries(test_nolan_kit PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_isaac_kit
    tests/test_isaac_kit.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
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
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_mina_kit PRIVATE include tests)
target_link_libraries(test_mina_kit PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_kade_kit
    tests/test_kade_kit.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_kade_kit PRIVATE include tests)
target_link_libraries(test_kade_kit PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_jeff_kit
    tests/test_jeff_kit.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_jeff_kit PRIVATE include tests)
target_link_libraries(test_jeff_kit PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_nyx_kit
    tests/test_nyx_kit.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
)
target_include_directories(test_nyx_kit PRIVATE include tests)
target_link_libraries(test_nyx_kit PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_gravon_kit
    tests/test_gravon_kit.cpp
    src/Logger.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/Effect.cpp
    src/EffectManager.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/CollisionSystem.cpp
    src/ItemRegistry.cpp
    src/AnimationController.cpp
    src/MatchDirector.cpp
    src/ObjectiveSystem.cpp
)
target_include_directories(test_gravon_kit PRIVATE include tests)
target_link_libraries(test_gravon_kit PRIVATE spdlog::spdlog SDL2::SDL2)

add_executable(test_headless_movement
    tests/test_headless_movement.cpp
    src/Logger.cpp
    src/NetworkClient.cpp
    src/transport/ENetTransport.cpp
    src/FileSystem.cpp
    src/MockWindow.cpp
    src/GameLoop.cpp
    src/InputSystem.cpp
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

# Audio settings: slider curve, master x channel, mute, clamped file.
add_executable(test_settings
    tests/test_settings.cpp
    src/Settings.cpp
    src/Logger.cpp
)
target_include_directories(test_settings PRIVATE include tests)
target_link_libraries(test_settings PRIVATE spdlog::spdlog)

# The generated planet as the engine loads it (regions, biomes, nesting).
add_executable(test_planet_map
    tests/test_planet_map.cpp
    src/Logger.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/TiledMap.cpp
    src/CollisionSystem.cpp
)
target_include_directories(test_planet_map PRIVATE include tests)
target_link_libraries(test_planet_map PRIVATE spdlog::spdlog SDL2::SDL2)
if(tmxlite_FOUND)
    target_link_libraries(test_planet_map PRIVATE tmxlite::tmxlite)
elseif(TARGET PkgConfig::TMXLITE)
    target_link_libraries(test_planet_map PRIVATE PkgConfig::TMXLITE)
endif()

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
add_test(NAME EventBus COMMAND test_eventbus)
add_test(NAME InputSystem COMMAND test_inputsystem)
add_test(NAME RemotePlayerInterpolation COMMAND test_remote_player_interpolation)
add_test(NAME ClientPrediction COMMAND test_client_prediction)
add_test(NAME CollisionSystem COMMAND test_collision)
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

add_executable(test_question_mix tests/test_question_mix.cpp)
target_include_directories(test_question_mix PRIVATE include tests)
target_link_libraries(test_question_mix PRIVATE spdlog::spdlog SDL2::SDL2)
add_test(NAME QuestionMix COMMAND test_question_mix)

# Player-facing text (issue #85): keys, placeholders, locale files.
add_executable(test_text
    tests/test_text.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/Logger.cpp
)
target_include_directories(test_text PRIVATE include tests)
target_link_libraries(test_text PRIVATE spdlog::spdlog SDL2::SDL2)
add_test(NAME Text COMMAND test_text)

add_test(NAME LifelineAnchors COMMAND test_lifeline_anchors)
add_test(NAME CameraAndFogOfWar COMMAND test_camera_fog)
add_test(NAME MusicZone COMMAND test_music_zone)
add_test(NAME MusicSystem COMMAND test_music_system)
add_test(NAME AnimationController COMMAND test_animation_controller)
add_test(NAME AnimationSystem COMMAND test_animation_system)
add_test(NAME GameLoop COMMAND test_gameloop)
add_test(NAME WadeKit COMMAND test_wade_kit)
add_test(NAME AutoAttack COMMAND test_auto_attack)
add_test(NAME Infusions COMMAND test_infusions)
add_test(NAME Crown COMMAND test_crown)
add_test(NAME SignatureTalents COMMAND test_signature_talents)
add_test(NAME CpuBuilds COMMAND test_cpu_builds)
add_test(NAME RoofTurrets COMMAND test_roof_turrets)
add_test(NAME Channeler COMMAND test_channeler)
add_test(NAME Diver COMMAND test_diver)
add_test(NAME EnemyWound COMMAND test_enemy_wound)
add_test(NAME HealthLedger COMMAND test_health_ledger)
add_test(NAME Warden COMMAND test_warden)
add_test(NAME H4Questions COMMAND test_h4_questions)
add_test(NAME Threat COMMAND test_threat)
add_test(NAME SetupCredit COMMAND test_setup_credit)
add_test(NAME ZephyrKit COMMAND test_zephyr_kit)
add_test(NAME Camping COMMAND test_camping)

add_executable(test_match_readiness tests/test_match_readiness.cpp)
target_include_directories(test_match_readiness PRIVATE include)
add_test(NAME MatchReadiness COMMAND test_match_readiness)
add_test(NAME NolanKit COMMAND test_nolan_kit)
add_test(NAME IsaacKit COMMAND test_isaac_kit)
add_test(NAME MinaKit COMMAND test_mina_kit)
add_test(NAME KadeKit COMMAND test_kade_kit)
add_test(NAME JeffKit COMMAND test_jeff_kit)
add_test(NAME NyxKit COMMAND test_nyx_kit)
add_test(NAME GravonKit COMMAND test_gravon_kit)
add_test(NAME PointsOfInterest COMMAND test_points_of_interest)
add_test(NAME CharacterSwap COMMAND test_character_swap)
add_test(NAME MusicDirector COMMAND test_music_director)
add_test(NAME HitSounds COMMAND test_hit_sounds)
add_test(NAME AbilitySounds COMMAND test_ability_sounds)
add_test(NAME Settings COMMAND test_settings)
add_test(NAME PlanetMap COMMAND test_planet_map)
set_tests_properties(PlanetMap PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
add_test(NAME InstanceMap COMMAND test_instance_map)
set_tests_properties(InstanceMap PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

# Full match on the real server with bot players (lobby -> 3 rounds -> boss).
# God mode makes the outcome deterministic: it must reach Victory.
add_test(NAME ArenaMatchFlow
         COMMAND ArenaSim --god --quiet --expect victory
                 --bots Suds,Gravon,Isaac,Zephyr,Mina,Volgore,Wade,Presidente)
set_tests_properties(ArenaMatchFlow PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
# The planet: three matches in a row on one server, each landing on a
# different crash site with the objectives in its reach.
add_test(NAME PlanetMatches
         COMMAND ArenaSim --map assets/maps/planet.tmx --god --quiet
                 --matches 3 --minutes 60 --expect victory
                 --bots Suds,Gravon,Isaac,Zephyr)
set_tests_properties(PlanetMatches PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
# The live lobby with server-owned CPU teammates and every playable kit.
add_test(NAME ManagedCrew COMMAND ArenaSim --check-crew)
add_test(NAME RoleAwareCrew COMMAND ArenaSim --check-roles)
set_tests_properties(ManagedCrew RoleAwareCrew PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
# Same match without god mode: either result is fine, it just has to finish.
add_test(NAME ArenaMatchBots COMMAND ArenaSim --quiet)
set_tests_properties(ArenaMatchBots PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
# The balance table (issue #113): batch mode runs and prints, two seeds.
add_test(NAME ArenaBalanceTable COMMAND ArenaSim --seeds 2)
set_tests_properties(ArenaBalanceTable PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    PASS_REGULAR_EXPRESSION "Per hero, mean per match")

# Explicit configure-time opt-in for externally managed server tests.
include(cmake/ServerIntegrationTests.cmake)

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
FetchContent_Declare(
    behaviortree_cpp
    URL https://github.com/BehaviorTree/BehaviorTree.CPP/archive/refs/tags/4.7.0.tar.gz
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
    src/CrewPilot.cpp
    src/CrewNav.cpp
    src/CrewBrain.cpp
    src/CpuBuilds.cpp
    src/EnemySystem.cpp
    src/EnemyInstance.cpp
    src/EffectManager.cpp
    src/ObjectiveSystem.cpp
    src/ArenaData.cpp
    src/Text.cpp
    src/AbilitySystem.cpp
    src/CharacterKits.cpp
    src/Infusions.cpp
    src/MatchDirector.cpp
    src/ArenaClient.cpp
    src/ArenaView.cpp
    src/FogOfWar.cpp
    src/EffectVisuals.cpp
    src/ArenaHud.cpp
    src/ArenaCrewHud.cpp
    src/ArenaIntro.cpp
    src/ArenaWorld.cpp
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
             "${CMAKE_SOURCE_DIR}/web/shell.html")

message(STATUS "WasmClient target configured for Emscripten")
message(STATUS "  Output: WasmClient.html, WasmClient.js, WasmClient.wasm, WasmClient.data")

endif() # EMSCRIPTEN

