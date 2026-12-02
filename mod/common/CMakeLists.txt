# Shared by every mod, no UE4SS dependency.
add_library(GSSCommon STATIC
    Platform.cpp
    Ini.cpp
)
target_include_directories(GSSCommon PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
# Doesn't link UE4SS, so its C++ standard isn't inherited.
target_compile_features(GSSCommon PUBLIC cxx_std_23)
target_link_libraries(GSSCommon PUBLIC shell32)
