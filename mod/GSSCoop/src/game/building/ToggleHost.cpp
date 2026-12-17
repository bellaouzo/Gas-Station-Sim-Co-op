// The host side of ToggleShare: a client's click made on the host's own door, lever or switch.
#include "core/protocol/ActionMessages.h"
#include "game/engine/ActorRead.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/players/LocalPlayer.h"
#include "ToggleShare.h"
#include "ToggleTable.h"

#include <format>
#include <string>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "doors";

const ToggleEntry* entry_at(std::uint8_t row)
{
    const auto entries = toggle_entries();
    return row < entries.size() ? &entries[row] : nullptr;
}

std::string where(const core::Vec3& p)
{
    return std::format("({:.0f}, {:.0f}, {:.0f})", p.x, p.y, p.z);
}

UObject* local_pawn()
{
    return field_object(find_local_controller(), STR("Pawn"));
}

} // namespace

core::ActionReply ToggleShare::on_request(core::PlayerId from, std::span<const std::uint8_t> data)
{
    const auto args = core::decode_toggle_click(data);
    const ToggleEntry* entry = args ? entry_at(args->row) : nullptr;
    if (!entry)
    {
        return {core::ActionStatus::BadArgs, {}, std::nullopt};
    }
    UObject* actor = m_running && m_role == core::Role::Host ? find(args->row, args->pos) : nullptr;
    if (!actor)
    {
        log_warn(k_system, std::format("player {} used a {} at {} that isn't in this world; ignored", from, entry->name,
                                       where(args->pos)));
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    // As if the host's own player had clicked it, so the host's AI sees the change.
    UObject* gs = game_state(m_now);
    const auto before = read_toggle(*entry, actor, gs);
    bool done = false;
    if (args->unlock && unlock_for(from, *entry, actor) && !try_unlock(*entry, actor))
    {
        // The click would check the host's own player for the key.
        done = apply_toggle(*entry, actor, gs, local_pawn(), 1);
    }
    else
    {
        done = click_toggle(actor, local_pawn());
    }
    if (!done)
    {
        log_warn(k_system, std::format("could not use the {} here", entry->name));
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    m_read.reset();
    const auto after = read_toggle(*entry, actor, gs);
    log_info(k_system, std::format("player {} used the {}; {}", from, entry->name,
                                   before != after && after ? std::format("it is now {}", int{*after})
                                                            : std::string("no change yet")));
    return {};
}

// The client's key opened its own copy; the host's opens without the host's key.
bool ToggleShare::unlock_for(core::PlayerId from, const ToggleEntry& entry, UObject* actor)
{
    const ToggleEntry* lock = entry.lock_row >= 0 ? entry_at(static_cast<std::uint8_t>(entry.lock_row)) : nullptr;
    if (!lock)
    {
        return false;
    }
    if (read_toggle(*lock, actor, nullptr).value_or(0) != 0)
    {
        return true;
    }
    if (!unlock_toggle(*lock, actor))
    {
        log_warn(k_system, std::format("could not unlock the {} for player {}", entry.name, from));
        return false;
    }
    log_info(k_system, std::format("player {} unlocked the {} with their key; unlocked here too", from, entry.name));
    return true;
}

} // namespace gsscoop::game
