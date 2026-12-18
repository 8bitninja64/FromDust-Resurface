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
set(FROMDUST_HOST_SOURCES src/fromdust_hooks.cpp)

# OBJECT and never STATIC, an archive drops the REX_EXPORT symbols.
add_library(fromdust_common OBJECT ${FROMDUST_HOST_SOURCES})
rexglue_setup_host_library(fromdust_common)

if (WIN32)
  add_executable(fromdust WIN32 src/main.cpp)
else ()
  add_executable(fromdust src/main.cpp)
endif ()

rexglue_setup_target(fromdust)
target_link_libraries(fromdust PRIVATE fromdust_common)
