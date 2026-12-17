#pragma once
// The unlock tags of the game's UActionManagerSubsystem: which features, tools and PC tabs are open
// (docs/systems/building.md, "Implemented: unlock tags"). Game thread only.
#include "core/protocol/UnlockMessages.h"
#include "core/tools/UnlockPresets.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class UnlockTags
{
  public:
    static bool check_layout(const char* system);

    // Both tag arrays, normalized; nullopt if they can't be read.
    static std::optional<core::UnlockTagsMsg> read(RC::Unreal::UObject* manager);
    // A number that changes when either array does, without building a name; nullopt if they can't be read.
    static std::optional<std::uint64_t> stamp(RC::Unreal::UObject* manager);

    // The game's own setters, which also tell the HUD and the stations listening for the change.
    static bool set_gameplay(RC::Unreal::UObject* manager, const std::string& tag, std::uint8_t state);
    static bool set_ui(RC::Unreal::UObject* manager, const std::string& tag, std::uint8_t state);

    struct Applied
    {
        int changed{};
        int failed{};
    };
    // Unlocks every tag of the set that isn't unlocked yet.
    static Applied unlock(RC::Unreal::UObject* manager, const core::UnlockSet& set);
    // How many tags of the set aren't unlocked here; nullopt if the tags can't be read.
    static std::optional<std::size_t> still_locked(RC::Unreal::UObject* manager, const core::UnlockSet& set);
};

} // namespace gsscoop::game
