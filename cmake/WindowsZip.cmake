# The windows-zip target: the zipped Windows tester build, with its readme.
#   cmake --build build-win --config Release --target windows-zip
# builds Client and Server, then runs cmake/MakeWindowsZip.cmake, which writes
# dist/AlienArena-windows-<sha>.zip. CI's windows-build job calls the same target.
# Only on Windows (MSVC): macOS and Linux cannot build the Windows client, so
# there the target stops with a message instead.

set(WINDOWS_ZIP_SCRIPT "${CMAKE_SOURCE_DIR}/cmake/MakeWindowsZip.cmake")

if(MSVC)
    # The app-local Visual C++ runtime: testers need no installer. CMake finds
    # the redistributable DLLs of the Visual Studio that built the game.
    set(CMAKE_INSTALL_UCRT_LIBRARIES OFF)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP ON)
    include(InstallRequiredSystemLibraries)
    string(REPLACE ";" "\n" crt_lines "${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS}")
    file(WRITE "${CMAKE_BINARY_DIR}/windows-zip-crt.txt" "${crt_lines}\n")

    add_custom_target(windows-zip
        COMMAND "${CMAKE_COMMAND}"
            "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}"
            "-DRELEASE_DIR=$<TARGET_FILE_DIR:Client>"
            "-DCRT_LIST=${CMAKE_BINARY_DIR}/windows-zip-crt.txt"
            "-DOUT_DIR=${CMAKE_SOURCE_DIR}/dist"
            -P "${WINDOWS_ZIP_SCRIPT}"
        COMMENT "Packaging the Windows zip (dist/AlienArena-windows-<sha>.zip)"
        VERBATIM)
    add_dependencies(windows-zip Client Server)
else()
    add_custom_target(windows-zip
        COMMAND "${CMAKE_COMMAND}" -E echo
            "windows-zip: the Windows client builds only on Windows (Visual Studio). "
            "Download CI's latest zip instead: see PLAYTEST.md, 'Testers on Windows'."
        COMMAND "${CMAKE_COMMAND}" -E false
        VERBATIM)
endif()

# The packaging script against stand-in files (tests/test_windows_zip.py).
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME WindowsZipScript
        COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tests/test_windows_zip.py")
    set_tests_properties(WindowsZipScript PROPERTIES
        ENVIRONMENT "CMAKE_COMMAND=${CMAKE_COMMAND}")
endif()
