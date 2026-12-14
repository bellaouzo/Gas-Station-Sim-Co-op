#include "Check.h"
#include "core/GameBuild.h"
#include "core/Version.h"

#include <string>

using namespace gsscoop::core;

TEST(game_build_note_only_for_another_known_build)
{
    CHECK(untested_build_note(k_tested_game_build).empty());
    CHECK(untested_build_note(0).empty());
    const std::string note = untested_build_note(k_tested_game_build + 1);
    CHECK(note.find(std::to_string(k_tested_game_build + 1)) != std::string::npos);
    CHECK(note.find(std::to_string(k_tested_game_build)) != std::string::npos);
    CHECK(note.find(k_mod_version) != std::string::npos);
}
