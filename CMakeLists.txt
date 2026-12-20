# fromdust - ReXGlue Recompiled Project
#
# The SDK package provides rexglue_project and the rexglue_setup_* functions.

cmake_minimum_required(VERSION 3.25)
project(fromdust LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (REXSDK_DIR)
  add_subdirectory("${REXSDK_DIR}" rexglue-sdk)
else ()
  find_package(rexglue 0.15.0 REQUIRED CONFIG)
endif ()
rexglue_project(fromdust OUTPUT_DIR generated/default)

# Host sources. src/main.cpp stays on the executable.
set(FROMDUST_HOST_SOURCES src/fromdust_hooks.cpp src/fromdust_mouse.cpp src/fromdust_shadows.cpp src/fromdust_menu_entry.cpp src/fromdust_audio.cpp)

# OBJECT and never STATIC, an archive drops the REX_EXPORT symbols.
add_library(fromdust_common OBJECT ${FROMDUST_HOST_SOURCES})
rexglue_setup_host_library(fromdust_common)

if (WIN32)
  add_executable(fromdust WIN32 src/main.cpp src/fromdust_menu.cpp src/fromdust_saves.cpp src/fromdust_remap.cpp)
else ()
  add_executable(fromdust src/main.cpp src/fromdust_menu.cpp src/fromdust_saves.cpp src/fromdust_remap.cpp)
endif ()

rexglue_setup_target(fromdust)
target_link_libraries(fromdust PRIVATE fromdust_common)
# Hooks in the game's menu, camera, power and water source code, which is the dustai module (a DLL of its own).
target_sources(fromdust_dustai_x360_f PRIVATE src/fromdust_menu_page.cpp src/fromdust_camera.cpp src/fromdust_sources.cpp src/fromdust_ambience.cpp src/fromdust_cheats.cpp)
# SDL3 (the SDK's shared copy) for the fast forward key in src/main.cpp and the controller in
# the Recomp Settings menu (src/fromdust_menu.cpp).
if (TARGET SDL3::SDL3)
  target_link_libraries(fromdust PRIVATE SDL3::SDL3)
else ()
  find_package(SDL3 CONFIG REQUIRED)
  target_link_libraries(fromdust PRIVATE SDL3::SDL3)
endif ()

# AVX2 (no FMA, so float results stay the same) for the terrain/water simulator,
# whose vector loops limit the frame rate. On by default; src/main.cpp refuses to start
# without AVX2. -DFROMDUST_SIM_AVX2=OFF builds for older CPUs.
option(FROMDUST_SIM_AVX2 "Build the simulator modules with AVX2" ON)
if (FROMDUST_SIM_AVX2)
  foreach (target fromdust_GalileoSimulatorWater fromdust_GalileoSimulatorWater_9_9)
    if (TARGET ${target})
      target_compile_options(${target} PRIVATE -mavx2)
    endif ()
  endforeach ()
endif ()
if (FROMDUST_SIM_AVX2)
  target_compile_definitions(fromdust PRIVATE FROMDUST_SIM_AVX2=1)
endif ()
