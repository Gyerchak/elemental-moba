cmake_minimum_required(VERSION 3.28)
project(elemental_moba LANGUAGES CXX)
# [U-771] a phone (Android, iOS): the libraries from their sources first (they keep their own build settings);
# EM_PHONE=ON on a PC builds the same way (a check of the phone build on the PC)
if(ANDROID OR IOS)
  set(EM_PHONE ON)
endif()
if(EM_PHONE)
  include(cmake/mobile.cmake)
endif()

# [U-01] C++23 only
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)  # [U-02]
endif()
add_compile_options(-Wall -Wextra -Wpedantic)
if(WIN32)  # [U-213] Windows headers must keep their hands off our names
  add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
  link_libraries(stdc++exp)  # std::print on the Windows console lives here
endif()

add_library(em_core STATIC src/map/default_map.cpp src/map/twisted_grove.cpp src/map/places.cpp src/map/mode_maps.cpp)  # [sec-modes] mode_maps  # [U-638] places
target_include_directories(em_core PUBLIC src)

file(GLOB_RECURSE EM_GAME_SRC CONFIGURE_DEPENDS src/game/*.cpp)
add_library(em_game STATIC ${EM_GAME_SRC})
target_link_libraries(em_game PUBLIC em_core)
if(ANDROID AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  # NDK r28 inlines hundreds of builders into one static initializer at -O3.
  # Keep the one-time registration calls separate to bound compiler memory.
  set_property(SOURCE src/game/skills/templates/registry.cpp APPEND PROPERTY
    COMPILE_OPTIONS "$<$<CONFIG:Release>:-fno-inline-functions>")
endif()

add_executable(sim_run tools/sim_run.cpp)
target_link_libraries(sim_run PRIVATE em_game)
# [U-592] the template fuzzer: own champions of random @ skills, every rule set, random commands
add_executable(fuzz_templates tools/fuzz_templates.cpp)
target_link_libraries(fuzz_templates PRIVATE em_game)

# [X-01][X-17] network + SDL3 client (system packages: sdl3, enet)
if(NOT EM_PHONE)  # ([U-771] a phone: cmake/mobile.cmake made them)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SDL3 REQUIRED IMPORTED_TARGET sdl3)
  pkg_check_modules(ENET REQUIRED IMPORTED_TARGET libenet)
  pkg_check_modules(SDL3TTF REQUIRED IMPORTED_TARGET sdl3-ttf)  # [U-250] real font text
endif()
file(GLOB EM_NET_SRC CONFIGURE_DEPENDS src/net/*.cpp)
add_library(em_net STATIC ${EM_NET_SRC} src/client/net_client.cpp)
target_link_libraries(em_net PUBLIC em_game PkgConfig::ENET PkgConfig::SDL3)
if(WIN32)
  target_link_libraries(em_net PUBLIC ws2_32 winmm)
endif()
file(GLOB_RECURSE EM_CLIENT_SRC CONFIGURE_DEPENDS src/client/*.cpp)
list(FILTER EM_CLIENT_SRC EXCLUDE REGEX "net_client\\.cpp$")
# [U-510][U-511] what the game, the champion maker and the server app share
set(EM_UI_SRC src/client/draw.cpp src/client/locale.cpp src/client/tool_shell.cpp src/client/resources.cpp
    src/client/audio.cpp src/client/vorbis.cpp src/client/settings.cpp src/client/custom_champions.cpp)
list(FILTER EM_CLIENT_SRC EXCLUDE REGEX "/(draw|locale|tool_shell|resources|audio|vorbis|settings|custom_champions)\\.cpp$")
add_library(em_ui STATIC ${EM_UI_SRC})
target_include_directories(em_ui SYSTEM PRIVATE third_party/stb)
target_link_libraries(em_ui PUBLIC em_game PkgConfig::SDL3 PkgConfig::SDL3TTF)
if(NOT EM_PHONE)
  add_executable(check_bot_decisions EXCLUDE_FROM_ALL tools/check_bot_decisions.cpp)
  target_link_libraries(check_bot_decisions PRIVATE em_game)
  add_executable(check_runtime EXCLUDE_FROM_ALL tools/check_runtime.cpp)
  target_link_libraries(check_runtime PRIVATE em_game)
  add_executable(check_audio EXCLUDE_FROM_ALL tools/check_audio.cpp)
  target_link_libraries(check_audio PRIVATE em_ui)
  add_executable(check_custom_champions EXCLUDE_FROM_ALL tools/check_custom_champions.cpp)
  target_link_libraries(check_custom_champions PRIVATE em_ui em_net)
endif()
if(WIN32)
  target_link_libraries(em_ui PUBLIC ws2_32)
endif()
# [U-667] the one 3D renderer (docs/RENDER3D.md): SDL_gpu on the SDL renderer's device, glTF models, skinning, the terrain mesh
file(GLOB EM_R3D_SRC CONFIGURE_DEPENDS src/render3d/*.cpp)
add_library(em_render3d STATIC ${EM_R3D_SRC})
target_link_libraries(em_render3d PUBLIC em_game PkgConfig::SDL3)  # [U-667] (the effects read the server's NetFx and the game's hitbox shapes)
# [U-529] the makers: programs of their own, and they also open inside the window of the game
add_library(em_makers STATIC src/apps/champion_maker.cpp src/apps/map_maker.cpp src/apps/item_maker.cpp src/apps/loadout_maker.cpp src/apps/unit_maker.cpp src/apps/rules_ui.cpp)
target_link_libraries(em_makers PUBLIC em_ui em_render3d)  # [U-667] (the champion maker shows the 3D model)
if(ANDROID)  # [U-771] SDL's Java part starts the game from libmain.so
  add_library(elemental_moba SHARED src/main.cpp ${EM_CLIENT_SRC})
  set_target_properties(elemental_moba PROPERTIES OUTPUT_NAME main)
else()
  add_executable(elemental_moba src/main.cpp ${EM_CLIENT_SRC})
endif()
target_link_libraries(elemental_moba PRIVATE em_makers em_ui em_net em_render3d)  # [U-667] the 3D world
if(EM_PHONE)  # [U-771] a phone: none of the programs below (the makers, the server, voice, face tracking, the tools)
  if(IOS)  # (an app: install/ios/make_ipa.sh puts its Info.plist and the game files in it)
    set_target_properties(elemental_moba PROPERTIES MACOSX_BUNDLE ON)
  endif()
  return()
endif()
foreach(M IN ITEMS "em_champion_maker;1" "em_map_maker;2" "em_item_maker;3" "em_loadout_maker;4" "em_unit_maker;5")
  list(GET M 0 NAME)
  list(GET M 1 NUM)
  add_executable(${NAME} src/apps/main_maker.cpp)
  target_compile_definitions(${NAME} PRIVATE EM_MAKER=${NUM})
  target_link_libraries(${NAME} PRIVATE em_makers)
endforeach()
# [U-551] control by the face: a program of its own, built where ONNX Runtime is found (the game works without it)
# [U-635] or an unpacked ONNX Runtime release: -DONNXRUNTIME_ROOT=<folder with include/ and lib/> (the CI's Linux build)
pkg_check_modules(ORT QUIET IMPORTED_TARGET libonnxruntime)
if(NOT ORT_FOUND AND ONNXRUNTIME_ROOT)
  find_path(ORT_INCLUDE onnxruntime_cxx_api.h PATHS "${ONNXRUNTIME_ROOT}/include" "${ONNXRUNTIME_ROOT}/include/onnxruntime" NO_DEFAULT_PATH)
  find_library(ORT_LIB onnxruntime PATHS "${ONNXRUNTIME_ROOT}/lib" NO_DEFAULT_PATH)
endif()
if(ORT_FOUND OR (ORT_INCLUDE AND ORT_LIB))
  add_executable(em_face src/apps/face_tracker.cpp)
  if(ORT_FOUND)
    target_link_libraries(em_face PRIVATE PkgConfig::ORT PkgConfig::SDL3)
  else()
    target_include_directories(em_face PRIVATE "${ORT_INCLUDE}")
    target_link_libraries(em_face PRIVATE "${ORT_LIB}" PkgConfig::SDL3)
  endif()
  message(STATUS "em_face (control by the face): yes")
else()
  message(STATUS "em_face (control by the face): no - ONNX Runtime not found (pkg-config libonnxruntime, or -DONNXRUNTIME_ROOT=...)")
endif()
# [U-553][U-554] the voice chat: its own program (server and client), so voice never slows the game
add_executable(em_voice src/apps/voice_app.cpp src/client/voice.cpp)
target_link_libraries(em_voice PRIVATE PkgConfig::SDL3 PkgConfig::ENET)
target_include_directories(em_voice PRIVATE src)
if(WIN32)
  target_link_libraries(em_voice PRIVATE ws2_32 winmm)
endif()
# [U-511] the server only: without the game, without joining as a player
add_executable(em_server src/apps/server_app.cpp)
target_link_libraries(em_server PRIVATE em_ui em_net)

# [U-667] its standalone viewer: the default map's terrain, buildings, trees and animated units from .glb files, frame times, --shot
add_executable(em_view3d tools/view3d.cpp)
target_link_libraries(em_view3d PRIVATE em_render3d em_net)  # [U-667] (em_net: net_fx, the effects as the server sends them)

# [U-197] generates the placeholder default resource pack (run once: ./build/make_default_pack)
add_executable(make_default_pack tools/make_default_pack.cpp)
target_link_libraries(make_default_pack PRIVATE em_game PkgConfig::SDL3)

add_executable(map_preview tools/map_preview.cpp)
target_link_libraries(map_preview PRIVATE em_core)

add_executable(sky_timeline tools/sky_timeline.cpp)
target_link_libraries(sky_timeline PRIVATE em_core)

# lists champions / skills / items as TSV for the art generator (tools/art/gen_art.py)
add_executable(dump_content tools/dump_content.cpp)
target_link_libraries(dump_content PRIVATE em_game)

# [U-593] Windows: the game's icon on its programs (from install/icons, made by tools/make_icons.py); the game, the
# makers and the voice helper open without a console window (the server keeps its console: it prints its log there)
if(WIN32)
  enable_language(RC)
  file(WRITE ${CMAKE_BINARY_DIR}/em_icon.rc "1 ICON \"${CMAKE_SOURCE_DIR}/install/icons/elemental-moba.ico\"\n")
  set(EM_WINDOW_PROGRAMS elemental_moba em_champion_maker em_map_maker em_item_maker em_loadout_maker em_unit_maker em_voice)
  foreach(T IN LISTS EM_WINDOW_PROGRAMS ITEMS em_server)
    target_sources(${T} PRIVATE ${CMAKE_BINARY_DIR}/em_icon.rc)
  endforeach()
  set_target_properties(${EM_WINDOW_PROGRAMS} PROPERTIES WIN32_EXECUTABLE ON)
endif()
