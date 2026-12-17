# Build with scripts/build.ps1 (config Game__Shipping__Win64).
cmake_minimum_required(VERSION 3.22)
project(GSSCoopMods LANGUAGES C CXX)

add_subdirectory(external/RE-UE4SS)
add_subdirectory(external/enet EXCLUDE_FROM_ALL)

# UE4SS puts /LTCG on every shipping link, its own and that of whatever links to it, but only UE4SS
# itself is compiled for it. On the mods it only makes the linker say that there was nothing to generate.
foreach(_config ${CMAKE_CONFIGURATION_TYPES})
    string(TOUPPER "${_config}" _config)
    string(REPLACE "/LTCG" "" CMAKE_SHARED_LINKER_FLAGS_${_config} "${CMAKE_SHARED_LINKER_FLAGS_${_config}}")
endforeach()
get_target_property(_ue4ss_link_options UE4SS INTERFACE_LINK_OPTIONS)
if(_ue4ss_link_options)
    string(REPLACE "/LTCG;" "" _ue4ss_link_options "${_ue4ss_link_options}")
    set_target_properties(UE4SS PROPERTIES INTERFACE_LINK_OPTIONS "${_ue4ss_link_options}")
endif()

add_subdirectory(mod/common)
add_subdirectory(mod/GSSCoop)
add_subdirectory(mod/GSSTracer)
