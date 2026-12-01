# Code shared by every mod (no UE4SS): clock, window focus, INI helpers.
# Include as "common/Platform.h" / "common/Ini.h".
add_library(GSSCommon STATIC
    Platform.cpp
    Ini.cpp
)
target_include_directories(GSSCommon PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
# Does not link UE4SS, so it does not inherit UE4SS's language standard; match it explicitly.
target_compile_features(GSSCommon PUBLIC cxx_std_23)
