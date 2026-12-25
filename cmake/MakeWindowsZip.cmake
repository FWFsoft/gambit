# Writes dist/AlienArena-windows-<sha>.zip: the Windows tester build.
# Run as a script (cmake -P) by the windows-zip target (cmake/WindowsZip.cmake),
# the same way on a developer's PC and in CI, so there is one copy of the logic.
#
# Inputs (-D):
#   SOURCE_DIR   repository root (assets, docs/windows/README.txt, git)
#   RELEASE_DIR  folder with Client.exe, Server.exe and the vcpkg DLLs
#   CRT_LIST     file with one Visual C++ runtime DLL path per line
#   OUT_DIR      where dist/<name>/ and dist/<name>.zip go
#
# The zip holds only what is listed here: the exes, the DLLs in RELEASE_DIR,
# the runtime DLLs from CRT_LIST, the files git tracks under assets/, README.txt
# and VERSION.txt. Nothing is copied from the working folder at large, so a
# stray settings.ini, test_output or a screenshot cannot get in. Any missing
# piece stops the script with a message instead of making a broken zip.
#
# In GitHub Actions (GITHUB_SHA set) the commit is GITHUB_SHA, as before, and
# the zip name goes to GITHUB_ENV as ZIP_NAME for the later steps.

cmake_minimum_required(VERSION 3.16)

foreach(var SOURCE_DIR RELEASE_DIR CRT_LIST OUT_DIR)
    if(NOT DEFINED ${var} OR "${${var}}" STREQUAL "")
        message(FATAL_ERROR "windows-zip: -D${var}= is required")
    endif()
endforeach()

function(fail)
    message(FATAL_ERROR "windows-zip: ${ARGN}")
endfunction()

# --- The commit -------------------------------------------------------------
find_program(GIT git)
if(NOT GIT)
    fail("git was not found on PATH (needed for the commit and the list of assets)")
endif()
if(DEFINED ENV{GITHUB_SHA} AND NOT "$ENV{GITHUB_SHA}" STREQUAL "")
    set(commit "$ENV{GITHUB_SHA}")
else()
    execute_process(COMMAND "${GIT}" -C "${SOURCE_DIR}" rev-parse HEAD
        OUTPUT_VARIABLE commit OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE rc ERROR_QUIET)
    if(NOT rc EQUAL 0)
        fail("${SOURCE_DIR} is not a git checkout, so there is no commit to name the zip")
    endif()
endif()
string(SUBSTRING "${commit}" 0 7 short)
# Uncommitted changes to tracked files: the zip no longer matches the commit.
execute_process(COMMAND "${GIT}" -C "${SOURCE_DIR}" status --porcelain --untracked-files=no
    OUTPUT_VARIABLE changes OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
set(dirty "")
if(NOT changes STREQUAL "")
    set(dirty "-dirty")
endif()
set(name "AlienArena-windows-${short}${dirty}")
set(dist "${OUT_DIR}/${name}")
set(zip "${OUT_DIR}/${name}.zip")

# --- Check every input before writing anything -----------------------------
foreach(exe Client.exe Server.exe)
    if(NOT EXISTS "${RELEASE_DIR}/${exe}")
        fail("${RELEASE_DIR}/${exe} is missing: build the Client and Server targets first")
    endif()
endforeach()
file(GLOB dlls "${RELEASE_DIR}/*.dll")
file(GLOB exes "${RELEASE_DIR}/*.exe")
if(NOT dlls)
    fail("no DLLs in ${RELEASE_DIR}: the vcpkg DLLs were not copied next to the exes")
endif()

if(NOT EXISTS "${CRT_LIST}")
    fail("${CRT_LIST} is missing: configure on Windows with Visual Studio")
endif()
file(STRINGS "${CRT_LIST}" crt_dlls)
list(FILTER crt_dlls EXCLUDE REGEX "^$")
if(NOT crt_dlls)
    fail("CMake found no Visual C++ runtime DLLs (InstallRequiredSystemLibraries); "
         "install the Visual Studio C++ redistributable files")
endif()
set(crt_names "")
foreach(dll IN LISTS crt_dlls)
    if(NOT EXISTS "${dll}")
        fail("Visual C++ runtime DLL not found: ${dll}")
    endif()
    get_filename_component(n "${dll}" NAME)
    list(APPEND crt_names "${n}")
endforeach()
foreach(required vcruntime140.dll msvcp140.dll)
    list(FIND crt_names "${required}" idx)
    if(idx EQUAL -1)
        fail("${required} is not among the runtime DLLs CMake found (${crt_names}); "
             "the zip would not start on a PC without Visual Studio")
    endif()
endforeach()

set(readme "${SOURCE_DIR}/docs/windows/README.txt")
if(NOT EXISTS "${readme}")
    fail("${readme} is missing")
endif()

# Only files git tracks: no settings.ini, test_output or local scratch.
execute_process(COMMAND "${GIT}" -C "${SOURCE_DIR}" -c core.quotepath=off ls-files -- assets
    OUTPUT_VARIABLE tracked RESULT_VARIABLE rc)
if(NOT rc EQUAL 0 OR tracked STREQUAL "")
    fail("git lists no tracked files under ${SOURCE_DIR}/assets")
endif()
string(REPLACE "\n" ";" tracked "${tracked}")
list(FILTER tracked EXCLUDE REGEX "^$")

# --- Build the folder -------------------------------------------------------
file(REMOVE_RECURSE "${dist}")
file(REMOVE "${zip}")
file(MAKE_DIRECTORY "${dist}")
file(COPY ${exes} ${dlls} ${crt_dlls} DESTINATION "${dist}")
foreach(f IN LISTS tracked)
    get_filename_component(sub "${f}" DIRECTORY)
    file(COPY "${SOURCE_DIR}/${f}" DESTINATION "${dist}/${sub}")
endforeach()
file(COPY "${readme}" DESTINATION "${dist}")
string(TIMESTAMP built "%Y-%m-%d %H:%M:%SZ" UTC)
file(WRITE "${dist}/VERSION.txt"
    "Alien Arena Windows test build\r\ncommit ${commit}${dirty}\r\nbuilt ${built}\r\n")

# A last look at the result, so a zip never ships without its core files.
foreach(must Client.exe Server.exe README.txt VERSION.txt vcruntime140.dll libsodium.dll
        tmxlite.dll)
    if(NOT EXISTS "${dist}/${must}")
        fail("${dist}/${must} did not make it into the folder")
    endif()
endforeach()
if(EXISTS "${dist}/settings.ini")
    fail("settings.ini is in the folder; it must never ship")
endif()

# --- Zip --------------------------------------------------------------------
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cf "${name}.zip" --format=zip -- "${name}"
    WORKING_DIRECTORY "${OUT_DIR}" RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    fail("could not write ${zip}")
endif()

message(STATUS "windows-zip: wrote ${zip}")
if(DEFINED ENV{GITHUB_ENV} AND NOT "$ENV{GITHUB_ENV}" STREQUAL "")
    file(APPEND "$ENV{GITHUB_ENV}" "ZIP_NAME=${name}\n")
endif()
