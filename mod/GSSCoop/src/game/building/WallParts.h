#pragma once
// Reads and replaces the parts (wall, window, door, pillar) the hammer swaps in a wall's place. Game thread only.
#include "core/sync/WallSwapSync.h"

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class WallParts
{
  public:
    // False, after one error line, if the walls or the save's wall record aren't laid out as expected.
    static bool check_layout(std::string_view system);

    void clear();

    // Every live wall but the local hammer's preview; pawn is the local player. Remembers each actor for
    // actor(). The list is this object's own and is rewritten by the next scan; a wall that looks as it did
    // on the scan before keeps its entry untouched.
    const std::vector<core::WallSeen>& scan(RC::Unreal::UObject* pawn);
    RC::Unreal::UObject* actor(core::EntityHandle handle) const;
    // The place of the wall the local player's hammer has open, if any. pawn is the local player.
    std::optional<std::string> edited_slot(RC::Unreal::UObject* pawn);
    // Places whose wall is open in a hammer here.
    std::set<std::string> busy(RC::Unreal::UObject* pawn);
    // The part with the paint it shows now.
    core::WallLook look_with_paint(RC::Unreal::UObject* wall);

    // Puts the part in the wall's place the way a save load does (GSSGameInstance:SpawnEditedWall), after
    // destroying the wall and its decals. False with the reason if nothing was changed or the call failed.
    bool replace(RC::Unreal::UObject* wall, const std::string& slot, const core::WallLook& look, std::string& why);

  private:
    struct Cached
    {
        RC::Unreal::FWeakObjectPtr weak;
        std::string slot;
        bool changed{};
        core::WallLook look;
        // What the look's mesh and materials were read from; compared only. The strings are built again
        // when one of these changes.
        const void* mesh{};
        std::uint64_t material0{};
        std::uint64_t material1{};
        std::uint32_t version{}; // a new number each time anything above changes
    };

    const Cached& describe(RC::Unreal::UObject* wall);

    std::unordered_map<core::EntityHandle, Cached> m_cache;
    std::vector<core::WallSeen> m_seen;
    std::vector<std::uint32_t> m_seen_versions; // the Cached::version each m_seen entry was copied at
    std::uint32_t m_versions{};
    RC::Unreal::FWeakObjectPtr m_last_edited;
    std::string m_last_slot;
};

std::string short_slot(const std::string& slot);
std::string part_text(const core::WallLook& look);

} // namespace gsscoop::game
