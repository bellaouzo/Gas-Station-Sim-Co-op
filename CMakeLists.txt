# Root build: UE4SS (pinned submodule) + ENet + the GSSCoop mod.
# Build with scripts/build.ps1 (config Game__Shipping__Win64). See docs/CONVENTIONS.md.
cmake_minimum_required(VERSION 3.22)
project(GSSCoopMods LANGUAGES C CXX)

add_subdirectory(external/RE-UE4SS)
add_subdirectory(external/enet EXCLUDE_FROM_ALL)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/mod/GSSCoop/CMakeLists.txt")
    add_subdirectory(mod/GSSCoop)
endif()
