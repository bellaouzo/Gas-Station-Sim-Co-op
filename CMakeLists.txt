# Root build: UE4SS (pinned submodule) + ENet + shared code + every C++ mod.
# Build with scripts/build.ps1 (config Game__Shipping__Win64). See docs/CONVENTIONS.md.
cmake_minimum_required(VERSION 3.22)
project(GSSCoopMods LANGUAGES C CXX)

add_subdirectory(external/RE-UE4SS)
add_subdirectory(external/enet EXCLUDE_FROM_ALL)

add_subdirectory(mod/common)
add_subdirectory(mod/GSSCoop)    # the co-op mod (shipped)
add_subdirectory(mod/GSSTracer)  # research: function-call tracer (not shipped)
