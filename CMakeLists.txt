# Build with scripts/build.ps1 (config Game__Shipping__Win64).
cmake_minimum_required(VERSION 3.22)
project(GSSCoopMods LANGUAGES C CXX)

add_subdirectory(external/RE-UE4SS)
add_subdirectory(external/enet EXCLUDE_FROM_ALL)

add_subdirectory(mod/common)
add_subdirectory(mod/GSSCoop)
add_subdirectory(mod/GSSTracer)
