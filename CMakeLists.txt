# FromDust.exe: the host program and the hooks. No game code: the game's executables are translated
# and compiled on the player's PC (src/fromdust_setup.cpp), here and in a release alike.

cmake_minimum_required(VERSION 3.25)
project(fromdust VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(rexglue 0.15.0 REQUIRED CONFIG)
if (NOT TARGET SDL3::SDL3)
  find_package(SDL3 CONFIG REQUIRED)
endif ()

# The F1 menu's "Buy me a coffee" mug (assets/ko-fi/README.md), built into the program.
set(FROMDUST_MUG "${CMAKE_SOURCE_DIR}/assets/ko-fi/rainbow-mug.png")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${FROMDUST_MUG}")
file(READ "${FROMDUST_MUG}" FROMDUST_MUG_BYTES HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," FROMDUST_MUG_BYTES "${FROMDUST_MUG_BYTES}")
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/coffee_mug.cpp" @ONLY CONTENT [[#include <cstddef>
extern const unsigned char kCoffeeMugPng[] = {@FROMDUST_MUG_BYTES@};
extern const size_t kCoffeeMugPngSize = sizeof(kCoffeeMugPng);
]])

add_executable(fromdust WIN32
  src/main.cpp src/fromdust_code.cpp src/fromdust_setup.cpp src/fromdust_launcher.cpp src/fromdust_launcher_art.cpp src/fromdust_links.cpp
  src/fromdust_menu.cpp src/fromdust_menu_links.cpp src/fromdust_pad_picture.cpp ${CMAKE_BINARY_DIR}/coffee_mug.cpp
  src/fromdust_saves.cpp src/fromdust_remap.cpp
  # hooks in the game's executable
  src/fromdust_hooks.cpp src/fromdust_mouse.cpp src/fromdust_shadows.cpp src/fromdust_menu_entry.cpp
  src/fromdust_audio.cpp
  # hooks in the game's menu, camera, power and water source code, which is the dustai module
  src/fromdust_menu_page.cpp src/fromdust_camera.cpp src/fromdust_sources.cpp src/fromdust_ambience.cpp
  src/fromdust_cheats.cpp)
set_target_properties(fromdust PROPERTIES OUTPUT_NAME FromDust)
target_include_directories(fromdust PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(fromdust PRIVATE FROMDUST_VERSION="${PROJECT_VERSION}" $<$<BOOL:${WIN32}>:_CRT_SECURE_NO_WARNINGS>)
target_link_libraries(fromdust PRIVATE rex::sdk SDL3::SDL3)
rexglue_configure_target(fromdust)
if (UNIX AND NOT APPLE)
  # The game modules look this one up in the program (src/module/module_glue.cpp).
  target_link_options(fromdust PRIVATE "-Wl,--export-dynamic-symbol=FromdustBindLinks")
endif ()
