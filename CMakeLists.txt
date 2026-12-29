# SPDX-License-Identifier: GPL-3.0-only
cmake_minimum_required(VERSION 3.24)
project(BoringCards98 VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(BC98_ENGINE_ONLY "Build only headless engine and bakery libraries/tests (no Nuski)" OFF)
option(BC98_SANITIZERS "Enable ASan + UBSan" OFF)
option(BC98_FETCH_NUSKI "Fetch Nuski from GitHub when NUSKI_SOURCE_DIR is not present locally" ON)
set(NUSKI_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../devtech/nuski" CACHE PATH "Path to Nuski source tree")

add_library(bc98_warnings INTERFACE)
if(MSVC)
  target_compile_options(bc98_warnings INTERFACE /W4 /utf-8 /permissive-)
else()
  target_compile_options(bc98_warnings INTERFACE -Wall -Wextra -Wpedantic)
endif()
if(BC98_SANITIZERS AND NOT MSVC)
  target_compile_options(bc98_warnings INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(bc98_warnings INTERFACE -fsanitize=address,undefined)
endif()

include(CTest)

add_library(bc98_catalog STATIC src/engine/catalog.cpp)
target_include_directories(bc98_catalog PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(bc98_catalog PRIVATE bc98_warnings)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/engine/solitaire.cpp" AND
   EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/engine/spatial.cpp")
  add_library(bc98_patience STATIC src/engine/solitaire.cpp src/engine/spatial.cpp)
  target_include_directories(bc98_patience PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(bc98_patience PUBLIC bc98_catalog PRIVATE bc98_warnings)
  if(BUILD_TESTING AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_solitaire.cpp")
    add_executable(test_solitaire tests/test_solitaire.cpp)
    target_link_libraries(test_solitaire PRIVATE bc98_patience bc98_warnings)
    add_test(NAME test_solitaire COMMAND test_solitaire)
  endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/engine/casino.cpp" AND
   EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/engine/tricks.cpp" AND
   EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/engine/melds.cpp")
  add_library(bc98_multi STATIC
    src/engine/casino.cpp
    src/engine/tricks.cpp
    src/engine/melds.cpp)
  target_include_directories(bc98_multi PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(bc98_multi PUBLIC bc98_catalog PRIVATE bc98_warnings)
  if(BUILD_TESTING AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_multi_games.cpp")
    add_executable(test_multi_games tests/test_multi_games.cpp)
    target_link_libraries(test_multi_games PRIVATE bc98_multi bc98_warnings)
    add_test(NAME test_multi_games COMMAND test_multi_games)
  endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/engine/world_east.cpp" AND
   EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/engine/world_west.cpp")
  add_library(bc98_world STATIC
    src/engine/world_east.cpp
    src/engine/world_west.cpp)
  target_include_directories(bc98_world PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(bc98_world PUBLIC bc98_catalog PRIVATE bc98_warnings)
  if(BUILD_TESTING AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_world_games.cpp")
    add_executable(test_world_games tests/test_world_games.cpp)
    target_link_libraries(test_world_games PRIVATE bc98_world bc98_warnings)
    add_test(NAME test_world_games COMMAND test_world_games)
  endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/engine/guidance.cpp")
  add_library(bc98_guidance STATIC src/engine/guidance.cpp)
  target_include_directories(bc98_guidance PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(bc98_guidance PUBLIC bc98_catalog PRIVATE bc98_warnings)
  if(BUILD_TESTING AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_guidance.cpp")
    add_executable(test_guidance tests/test_guidance.cpp)
    target_link_libraries(test_guidance PRIVATE bc98_guidance bc98_warnings)
    add_test(NAME test_guidance COMMAND test_guidance)
  endif()
endif()

if(TARGET bc98_patience AND TARGET bc98_multi AND TARGET bc98_world AND TARGET bc98_guidance)
  add_library(bc98_engine STATIC src/engine/engine.cpp)
  target_include_directories(bc98_engine PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(bc98_engine PUBLIC bc98_patience bc98_multi bc98_world bc98_guidance PRIVATE bc98_warnings)
endif()

if(NOT BC98_ENGINE_ONLY)
  set(NUSKI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(NUSKI_BUILD_GALLERY OFF CACHE BOOL "" FORCE)
  set(NUSKI_INSTALL OFF CACHE BOOL "" FORCE)
  if(BC98_SANITIZERS)
    set(NUSKI_SANITIZERS ON CACHE BOOL "" FORCE)
  endif()
  if(EXISTS "${NUSKI_SOURCE_DIR}/CMakeLists.txt")
    add_subdirectory("${NUSKI_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/nuski-deps" EXCLUDE_FROM_ALL)
  elseif(BC98_FETCH_NUSKI)
    include(FetchContent)
    FetchContent_Declare(
      nuski
      GIT_REPOSITORY https://github.com/kuzkicom/nuski.git
      GIT_TAG main
      GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(nuski)
  endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/render/bakery.cpp")
  add_library(bc98_bakery STATIC
    src/render/bakery.cpp
    src/render/bakery_backs.cpp
    src/render/bakery_print.cpp
    src/render/bakery_faces.cpp
    src/render/bakery_felts.cpp)
  target_include_directories(bc98_bakery PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_compile_definitions(bc98_bakery PRIVATE
    BC98_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")
  target_link_libraries(bc98_bakery PUBLIC bc98_catalog PRIVATE bc98_warnings)
  if(TARGET Nuski::gfx)
    target_compile_definitions(bc98_bakery PRIVATE BC98_HAS_NUSKI_PNG=1)
    target_link_libraries(bc98_bakery PRIVATE Nuski::gfx)
  endif()
  if(BUILD_TESTING AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_bakery.cpp")
    add_executable(test_bakery tests/test_bakery.cpp)
    target_compile_definitions(test_bakery PRIVATE
      BC98_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")
    target_link_libraries(test_bakery PRIVATE bc98_bakery bc98_warnings)
    add_test(NAME test_bakery COMMAND test_bakery)
  endif()
endif()

if(NOT BC98_ENGINE_ONLY AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp" AND TARGET bc98_engine AND TARGET bc98_bakery AND TARGET Nuski::app)

  # Compile the desktop once so tests and the shipped program exercise identical code.
  add_library(bc98_desktop STATIC
    src/render/card_anim.cpp
    src/render/table_widget.cpp
    src/audio/sound_director.cpp
    src/persist/ledger.cpp
    src/persist/form52b_pdf.cpp
    src/shell/boss_key.cpp
    src/shell/desktop.cpp
    src/shell/styles.cpp
    src/shell/style_chooser.cpp
    src/shell/stationery.cpp
    src/shell/activities.cpp
    src/shell/printing.cpp
    src/shell/app_shell.cpp)
  target_include_directories(bc98_desktop PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_compile_definitions(bc98_desktop PUBLIC
    BC98_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
    BC98_FALLBACK_FONT="${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/LiberationSans-Regular.ttf")
  target_link_libraries(bc98_desktop PUBLIC bc98_engine bc98_bakery Nuski::app
    Nuski::agent Nuski::audio Nuski::store Nuski::pdf Nuski::devtools bc98_warnings)
  add_executable(boringcards98 src/main.cpp)
  target_link_libraries(boringcards98 PRIVATE bc98_desktop)

  if(BUILD_TESTING)
    foreach(name IN ITEMS app_integration sessions)
      add_executable(test_${name} tests/test_${name}.cpp)
      target_link_libraries(test_${name} PRIVATE bc98_desktop)
      add_test(NAME test_${name} COMMAND test_${name})
    endforeach()
  endif()

  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    install(TARGETS boringcards98 RUNTIME DESTINATION bin)
    install(DIRECTORY assets/ DESTINATION share/boringcards98/assets)
    install(FILES README.md THIRD_PARTY_NOTICES.md DESTINATION share/doc/boringcards98)
    install(DIRECTORY LICENSES DESTINATION share/doc/boringcards98)
    install(FILES packaging/boringcards98.desktop DESTINATION share/applications)
    install(FILES packaging/boringcards98.svg DESTINATION share/icons/hicolor/scalable/apps)
    set(CPACK_GENERATOR "TGZ")
    set(CPACK_PACKAGE_NAME "BoringCards98")
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
    set(CPACK_PACKAGE_FILE_NAME "BoringCards98-${PROJECT_VERSION}-Linux-${CMAKE_SYSTEM_PROCESSOR}")
    include(CPack)
  endif()
endif()
