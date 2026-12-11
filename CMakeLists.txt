cmake_minimum_required(VERSION 4.2)


# >>> The game the build is for, the framework's option: VR (Fallout 4 VR) or FLAT (flat Fallout 4). One source makes a DLL
# for each, by its own name; the flat presets build FLAT in build-flat/.
set(F4CF_RUNTIME "VR" CACHE STRING "The game the build is for: VR (Fallout 4 VR) or FLAT (flat Fallout 4)")

# >>> Project
if(F4CF_RUNTIME STREQUAL "FLAT")
  set(NAME "ModsConfigFO4")
  set(FRIENDLY_NAME "Mods Config FO4")
  set(GAME_DATA_DIR "mod-flat")
else()
  set(NAME "ModsConfigFO4VR")
  set(FRIENDLY_NAME "Mods Config FO4 VR")
  set(GAME_DATA_DIR "mod-vr")
endif()
set(VERSION 1.2.1)

message(">>> Start build for '${NAME}' v${VERSION}")

# >>> Folders
set(ROOT_DIR  "${CMAKE_CURRENT_SOURCE_DIR}")
set(SOURCE_DIR "${ROOT_DIR}/src")
set(BUILD_DIR "${CMAKE_CURRENT_BINARY_DIR}")

# >>> Include guards
if(PROJECT_SOURCE_DIR STREQUAL PROJECT_BINARY_DIR)
  message(FATAL_ERROR ">> In-source builds not allowed. Please make a new directory (called a build directory) and run CMake from there.")
endif()

# >>> Set variable from environment by same name
macro(set_from_environment VARIABLE)
  if(NOT DEFINED ${VARIABLE} AND DEFINED ENV{${VARIABLE}})
    set(${VARIABLE} $ENV{${VARIABLE}})
  endif()
endmacro()


# >>> Setup vcpkg
message(">>> Setup vcpkg")
set_from_environment(VCPKG_ROOT)
if(DEFINED VCPKG_ROOT)
  set(CMAKE_TOOLCHAIN_FILE "${VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake" CACHE STRING "")
  set(VCPKG_TARGET_TRIPLET "x64-windows-static" CACHE STRING "")
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "")
else()
  message(FATAL_ERROR ">> Variable VCPKG_ROOT is not set!")
endif()


# >>> Locate FO4-CommonFramework (submodule or external path)
if(DEFINED F4VR_COMMON_FRAMEWORK_PATH AND NOT F4VR_COMMON_FRAMEWORK_PATH STREQUAL "")
  set(F4VR_COMMON_FRAMEWORK_PATH_SELECTED ${F4VR_COMMON_FRAMEWORK_PATH} CACHE STRING "" FORCE)
  message(">>> Using FO4-CommonFramework from custom variable: '${F4VR_COMMON_FRAMEWORK_PATH_SELECTED}'")
else()
  set(F4VR_COMMON_FRAMEWORK_PATH_SELECTED "${ROOT_DIR}/external/FO4-CommonFramework" CACHE STRING "" FORCE)
  message(">>> Using FO4-CommonFramework in external: '${F4VR_COMMON_FRAMEWORK_PATH_SELECTED}'")
endif()
# Verify path is correct
if(NOT EXISTS "${F4VR_COMMON_FRAMEWORK_PATH_SELECTED}/src/core/ModBase.h")
  message(FATAL_ERROR ">> FO4-CommonFramework path not found in '${F4VR_COMMON_FRAMEWORK_PATH_SELECTED}'!\n >> Did you init submodules? (git submodule update --init --recursive)\n >> or set F4VR_COMMON_FRAMEWORK_PATH?")
endif()

# >>> Create Project
project(${NAME} VERSION ${VERSION} LANGUAGES CXX)
message(">>> Building project '${PROJECT_NAME}' v:${PROJECT_VERSION}")
message(">>> Using found FO4-CommonFramework in: '${F4VR_COMMON_FRAMEWORK_PATH_SELECTED}'")

# >>> Build flags
add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_DEBUG OFF)

# >>> Bring in the framework (it brings CommonLibF4 transitively)
add_subdirectory(${F4VR_COMMON_FRAMEWORK_PATH_SELECTED} "FO4-CommonFramework" EXCLUDE_FROM_ALL)
# >>> IMPORTANT:
# For CommonLibF4 to build successfully you must satisfy it's vcpkg dependencies
# AND specify <"builtin-baseline": "5cd4931b18d49c77074703cf293a7837ac7506fa">, the baseline the framework is built and tested against


# >>> Version & resource files
configure_file(${ROOT_DIR}/cmake/version.rc.in  ${BUILD_DIR}/version.rc  @ONLY)
configure_file(${ROOT_DIR}/cmake/Version.h.in   ${BUILD_DIR}/include/Version.h @ONLY)
configure_file(${ROOT_DIR}/cmake/resources.rc.in ${BUILD_DIR}/resources.rc @ONLY)
source_group(TREE ${BUILD_DIR} FILES ${BUILD_DIR}/include/Version.h ${BUILD_DIR}/resources.rc)

# >>> Sources
file(GLOB_RECURSE headers CONFIGURE_DEPENDS "${SOURCE_DIR}/*.h")
file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${SOURCE_DIR}/*.cpp")
file(GLOB_RECURSE inls    CONFIGURE_DEPENDS "${SOURCE_DIR}/*.inl")
# Each build leaves out the other runtime's files. VR only: the panel in the world with its wrist buttons and the
# haptic preview (GameMenu), tuning a transform in the world, and FRIK's API. Flat only: its game side of the menu
# (FlatGameMenu) and the host of MCM's keybind calls (McmHost). A shared file guards its VR lines with #ifdef ENABLE_FALLOUT_VR.
if(F4CF_RUNTIME STREQUAL "FLAT")
  set(other_runtime "/src/GameMenu\\." "/src/AdjustInWorld\\." "/src/api/FRIKApi\\.h")
else()
  set(other_runtime "/src/FlatGameMenu\\." "/src/mcm/McmHost\\.")
endif()
foreach(pattern ${other_runtime})
  list(FILTER headers EXCLUDE REGEX "${pattern}")
  list(FILTER sources EXCLUDE REGEX "${pattern}")
endforeach()
source_group(TREE ${ROOT_DIR} FILES ${headers} ${sources} ${inls})

# >>> Resource files
# both games' builds embed the one config, whose keys of the other game they ignore
list(APPEND resource_files
  "${ROOT_DIR}/data/config/ModsConfigFO4.toml"
)
# NOTE: Additional resources added here

# >>> Target (DLL)
add_library(${PROJECT_NAME} SHARED
  ${headers}
  ${sources}
  ${inls}
  ${resource_files}
  ${BUILD_DIR}/include/Version.h
  ${BUILD_DIR}/version.rc
  ${BUILD_DIR}/resources.rc
  "${ROOT_DIR}/.clang-format"
  "${ROOT_DIR}/.editorconfig"
)

# >>> C++ standard & defs
target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_23)
target_compile_definitions(${PROJECT_NAME} PRIVATE _UNICODE)

# >>> Includes
target_include_directories(${PROJECT_NAME}
  PRIVATE
    ${BUILD_DIR}/include
    ${SOURCE_DIR}
)

# >>> Dependencies
# Link only the framework; it re-exports CommonLibF4 and other usage requirements.
target_link_libraries(${PROJECT_NAME}
  PRIVATE
    F4CF::framework
)

# cpptrace via vcpkg
find_package(cpptrace CONFIG REQUIRED)
target_link_libraries(${PROJECT_NAME} PRIVATE cpptrace::cpptrace)

# zlib via vcpkg: a mod's lib.swf, which holds the images of its MCM menu, is compressed with it
find_package(ZLIB REQUIRED)
target_link_libraries(${PROJECT_NAME} PRIVATE ZLIB::ZLIB)

# >>> PCH
target_precompile_headers(${PROJECT_NAME} PRIVATE src/PCH.h)

# >>> Compile / Link options
target_compile_options(${PROJECT_NAME}
  PRIVATE
    /sdl # Enable Additional Security Checks
	/utf-8 # Set Source and Executable character sets to UTF-8
	/Zi # Debug Information Format

	/permissive- # Standards conformance

	/Zc:alignedNew # C++17 over-aligned allocation
	/Zc:auto # Deduce Variable Type
	/Zc:char8_t
	/Zc:__cplusplus # Enable updated __cplusplus macro
	/Zc:externC
	/Zc:externConstexpr # Enable extern constexpr variables
	/Zc:forScope # Force Conformance in for Loop Scope
	/Zc:hiddenFriend
	/Zc:implicitNoexcept # Implicit Exception Specifiers
	/Zc:lambda
	/Zc:noexceptTypes # C++17 noexcept rules
	/Zc:preprocessor # Enable preprocessor conformance mode
	/Zc:referenceBinding # Enforce reference binding rules
	/Zc:rvalueCast # Enforce type conversion rules
	/Zc:sizedDealloc # Enable Global Sized Deallocation Functions
	/Zc:strictStrings # Disable string literal type conversion
	/Zc:ternary # Enforce conditional operator rules
	/Zc:threadSafeInit # Thread-safe Local Static Initialization
	/Zc:tlsGuards
	/Zc:trigraphs # Trigraphs Substitution
	/Zc:wchar_t # wchar_t Is Native Type

	/external:anglebrackets
	/external:W0

    /W4 # Warning level
    # Tracy: the framework's profiling configuration, a Release build with the Tracy client
    "$<$<CONFIG:Release,Tracy>:/Zc:inline;/JMC-;/Ob3>"
)

target_link_options(${PROJECT_NAME}
  PRIVATE
    /WX # Treat Linker Warnings as Errors
    "$<$<CONFIG:DEBUG>:/INCREMENTAL;/OPT:NOREF;/OPT:NOICF>"
    "$<$<CONFIG:Release,Tracy>:/INCREMENTAL:NO;/OPT:REF;/OPT:ICF;/DEBUG:FULL>"
)

# >>> fix a warning with /Ob2 being overridden with /Ob3
string(REPLACE "/Ob2" "/Ob3" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")
string(REPLACE "/Ob2" "/Ob3" CMAKE_CXX_FLAGS_TRACY "${CMAKE_CXX_FLAGS_TRACY}")

# >>> Copy the DLL, data/mod, this game's data folder and the panel's texts (as <target>_<language>.txt) into the game
# on each build, as CMakeUserPresets.json sets it (POST_BUILD_COPY_PLUGIN, COPY_PLUGIN_BASE_PATH), see
# external/FO4-CommonFramework/cmake/copy-to-game.cmake
f4cf_copy_to_game(${PROJECT_NAME} DATA_DIRS "${ROOT_DIR}/data/mod" "${ROOT_DIR}/data/${GAME_DATA_DIR}" STRINGS "${ROOT_DIR}/data/strings/ModsConfigFO4_en.txt")

# >>> Target to package the mod into a versioned .7z file in build/package/, see cmake/package.cmake
# Not part of a normal build, build it explicitly: `cmake --build build --config Release --target package_mod`
# or a build preset with "targets": ["package_mod"]. It builds the plugin first when it is out of date.
add_custom_target(package_mod
  COMMAND ${CMAKE_COMMAND}
          "-DPROJECT_NAME=${PROJECT_NAME}"
          "-DPROJECT_FRIENDLY_NAME=${FRIENDLY_NAME}"
          "-DPROJECT_VERSION=${PROJECT_VERSION}"
          "-DROOT_DIR=${ROOT_DIR}"
          "-DFRAMEWORK_DIR=${F4VR_COMMON_FRAMEWORK_PATH_SELECTED}"
          "-DBUILD_DIR=${BUILD_DIR}"
          "-DTARGET_FILE=$<TARGET_FILE:${PROJECT_NAME}>"
          "-DTARGET_PDB_FILE=$<TARGET_PDB_FILE:${PROJECT_NAME}>"
          "-DCONFIG=$<CONFIG>"
          "-DGAME_DATA_DIR=${GAME_DATA_DIR}"
          -P "${ROOT_DIR}/cmake/package.cmake"
  COMMENT "Packaging ${PROJECT_NAME} into '${BUILD_DIR}/package/'"
  VERBATIM
)
add_dependencies(package_mod ${PROJECT_NAME})


# >>> Unit tests (tests/), run with `ctest --test-dir build -C Release`. They need catch2 in vcpkg.json.
# See external/FO4-CommonFramework/docs/mod-tests.md
option(MOD_BUILD_TESTS "Build the mod's unit tests" ON)
if(MOD_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
  # the config spec checker, built of the same game-free pieces as the tests (tools/config-spec-check/)
  add_subdirectory(tools/config-spec-check)
endif()
