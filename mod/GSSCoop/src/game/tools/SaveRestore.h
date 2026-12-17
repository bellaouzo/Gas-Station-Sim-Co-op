#pragma once
// Putting a saves backup back from the Host tools: where CoopController's restore has got to.
#include <string>

namespace gsscoop::game
{

struct SaveRestore
{
    enum class Stage
    {
        ToMenu,
        Copy,
        Continue,
        Quit, // the copy is in place but the game's save list is stale: close so a restart reads it
    };
    Stage stage{Stage::ToMenu};
    std::string folder; // the SaveGames_backup_* folder being put back
    double since{};     // when the stage began
    std::string slot;   // the save Continue is expected to load
};

} // namespace gsscoop::game
