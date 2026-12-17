#include "core/sync/DennisSync.h"
#include "DennisActors.h"
#include "DennisShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/Log.h"
#include "game/players/PuppetManager.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "events";

} // namespace

// Customer_Denis_C:ReceiveTick runs TryThrowBomb at player 0 only, which on the host is the host's own
// player. This makes the same check against each client's puppet and runs the game's own throw. The
// montage reaches the replicas through CustomerShare, and its bombThrow notify drops a StinkBomb_bp_C on
// every machine, which slows the player standing in it there.
void DennisShare::aim_bombs(SyncContext& ctx)
{
    if (m_pawns.empty())
    {
        return;
    }
    std::vector<core::DennisBombPlayer> players;
    for (const core::PlayerView& player : ctx.session.players())
    {
        UObject* puppet = player.is_local ? nullptr : m_puppets.actor(player.id);
        if (live_actor(puppet))
        {
            players.push_back({player.id, actor_location(puppet)});
        }
    }
    if (players.empty())
    {
        return;
    }
    for (const auto& [handle, weak] : m_pawns)
    {
        UObject* pawn = weak.Get();
        const auto state = live_actor(pawn) ? read_bomb_state(pawn) : std::nullopt;
        const auto target = state ? core::dennis_bomb_target(*state, players) : std::nullopt;
        if (target && throw_bomb(pawn))
        {
            log_info(k_system,
                     std::format("Dennis {} threw a stink bomb at player {}", m_roster.id_of(handle), *target));
        }
    }
}

} // namespace gsscoop::game
