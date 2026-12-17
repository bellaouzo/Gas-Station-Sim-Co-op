#include "WallSwapShare.h"

#include "core/protocol/ActionMessages.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"

#include <algorithm>
#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "walls";

const core::WallSeen* find_slot(const std::vector<core::WallSeen>& seen, const std::string& slot)
{
    auto it = std::find_if(seen.begin(), seen.end(), [&](const core::WallSeen& s) { return s.slot == slot; });
    return it == seen.end() ? nullptr : &*it;
}

} // namespace

void WallSwapShare::install(HookRegistry&)
{
    m_actions.handle(core::k_action_swap_wall,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_swap(from, args); });
}

void WallSwapShare::routes(SyncRouter& router)
{
    router.on<core::WallSwapMsg>([this](SyncContext&, core::PlayerId, const core::WallSwapMsg& m) { on_state(m); });
}

void WallSwapShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_running = WallParts::check_layout(k_system);
}

void WallSwapShare::stop()
{
    m_running = false;
    m_parts.clear();
    m_sync.clear();
    m_pawn = FWeakObjectPtr();
    m_scan.reset();
    m_incoming.clear();
    m_reported = false;
    m_sent = 0;
    m_made = 0;
    m_failed = 0;
}

void WallSwapShare::update(UWorld*, UObject* pawn, double now)
{
    if (!m_running)
    {
        return;
    }
    m_pawn = FWeakObjectPtr(pawn);
    m_now = now;
    if (auto slot = m_parts.edited_slot(pawn))
    {
        m_sync.touched(*slot, now);
    }
}

void WallSwapShare::tick(SyncContext& ctx)
{
    if (!m_running || ctx.session.local_id() == core::k_no_player)
    {
        return;
    }
    m_now = ctx.now;
    if (m_scan.waiting(ctx.now))
    {
        return;
    }
    m_scan.wait(ctx.now);
    UObject* pawn = m_pawn.Get();
    const std::vector<core::WallSeen>& seen = m_parts.scan(pawn);
    log_first(seen);
    const auto busy = m_parts.busy(pawn);
    report(ctx, m_sync.scan(seen, ctx.now));
    if (host())
    {
        take_incoming(ctx, seen, busy);
    }
    else
    {
        follow_host(seen, busy);
    }
}

void WallSwapShare::log_first(const std::vector<core::WallSeen>& seen)
{
    if (m_reported || seen.empty())
    {
        return;
    }
    m_reported = true;
    const auto changed = std::count_if(seen.begin(), seen.end(), [](const core::WallSeen& s) { return s.changed; });
    log_info(k_system,
             std::format("watching {} wall places for the hammer; {} hold a changed part", seen.size(), changed));
}

void WallSwapShare::report(SyncContext& ctx, const std::vector<core::WallSeen>& changes)
{
    for (const core::WallSeen& s : changes)
    {
        UObject* wall = m_parts.actor(s.handle);
        const core::WallLook look = wall ? m_parts.look_with_paint(wall) : core::WallLook{};
        if (!look.valid())
        {
            log_warn(k_system, std::format("this player changed wall {}, but its part can't be sent ({})",
                                           short_slot(s.slot), part_text(s.look)));
            continue;
        }
        ++m_sent;
        if (host())
        {
            ctx.out.broadcast(core::WallSwapMsg{s.slot, look});
            log_info(k_system, std::format("this player changed wall {} to {}; sent to everyone", short_slot(s.slot),
                                           part_text(look)));
            continue;
        }
        m_sync.on_host(s.slot, look); // the host takes it, so it isn't put back
        const std::string name = short_slot(s.slot);
        m_actions.request(ctx, core::k_action_swap_wall, core::k_no_entity, core::encode_swap({s.slot, look}),
                          [name](const core::ActionOutcome& outcome) {
                              if (outcome.status != core::ActionStatus::Accepted)
                              {
                                  log_warn(k_system, std::format("the host didn't take the change of wall {} "
                                                                 "(status {})",
                                                                 name, static_cast<int>(outcome.status)));
                              }
                          });
        log_info(k_system, std::format("this player changed wall {} to {}; asking the host to make it too", name,
                                       part_text(look)));
    }
}

bool WallSwapShare::replace(const core::WallSeen& at, const core::WallLook& look)
{
    UObject* wall = m_parts.actor(at.handle);
    if (!wall)
    {
        return false;
    }
    m_sync.applying(at.slot, m_now);
    std::string why;
    if (!m_parts.replace(wall, at.slot, look, why))
    {
        ++m_failed;
        log_warn(k_system,
                 std::format("could not change wall {} to {}: {}", short_slot(at.slot), part_text(look), why));
        return false;
    }
    ++m_made;
    return true;
}

// Host: a client's change, once this player's hammer doesn't have the same wall open.
void WallSwapShare::take_incoming(SyncContext& ctx, const std::vector<core::WallSeen>& seen,
                                  const std::set<std::string>& busy)
{
    for (auto it = m_incoming.begin(); it != m_incoming.end();)
    {
        const std::string slot = it->first;
        const Incoming in = it->second;
        const core::WallSeen* at = find_slot(seen, slot);
        if (!at)
        {
            log_warn(k_system,
                     std::format("player {} changed wall {}, which isn't loaded here", in.from, short_slot(slot)));
            it = m_incoming.erase(it);
            continue;
        }
        if (busy.contains(slot))
        {
            ++it;
            continue;
        }
        it = m_incoming.erase(it);
        if (!core::same_part(at->look, in.look) && !replace(*at, in.look))
        {
            if (UObject* wall = m_parts.actor(at->handle))
            {
                ctx.out.to_player(in.from, core::WallSwapMsg{slot, m_parts.look_with_paint(wall)});
            }
            continue;
        }
        ctx.out.broadcast_except(in.from, core::WallSwapMsg{slot, in.look}, core::Channel::Reliable);
        log_info(k_system, std::format("player {} changed wall {} to {}; made here and sent to the others", in.from,
                                       short_slot(slot), part_text(in.look)));
    }
}

void WallSwapShare::follow_host(const std::vector<core::WallSeen>& seen, const std::set<std::string>& busy)
{
    for (const auto& [slot, look] : m_sync.due(seen, busy))
    {
        const core::WallSeen* at = find_slot(seen, slot);
        if (at && replace(*at, look))
        {
            m_sync.made(slot);
            log_info(k_system, std::format("wall {} is now {}, as on the host (was {})", short_slot(slot),
                                           part_text(look), part_text(at->look)));
        }
    }
}

void WallSwapShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    std::size_t sent = 0;
    for (const core::WallSeen& s : m_parts.scan(m_pawn.Get()))
    {
        UObject* wall = s.changed ? m_parts.actor(s.handle) : nullptr;
        if (!wall)
        {
            continue;
        }
        if (core::WallLook look = m_parts.look_with_paint(wall); look.valid())
        {
            ctx.out.to_player(id, core::WallSwapMsg{s.slot, std::move(look)});
            ++sent;
        }
    }
    log_info(k_system, std::format("sent player {} the {} walls changed with the hammer", id, sent));
}

core::ActionReply WallSwapShare::on_swap(core::PlayerId from, std::span<const std::uint8_t> data)
{
    const auto args = m_running ? core::decode_swap(data) : std::nullopt;
    if (!args)
    {
        return core::ActionReply{core::ActionStatus::BadArgs, {}, {}};
    }
    m_incoming[args->slot] = Incoming{from, args->look};
    m_scan.reset();
    return core::ActionReply{};
}

void WallSwapShare::on_state(const core::WallSwapMsg& msg)
{
    if (!m_running || host())
    {
        return;
    }
    const auto before = m_sync.host_look(msg.slot);
    m_sync.on_host(msg.slot, msg.look);
    m_scan.reset();
    if (before && core::same_part(*before, msg.look))
    {
        return;
    }
    const bool open = m_parts.busy(m_pawn.Get()).contains(msg.slot);
    log_info(k_system, std::format("the host's wall {} is {}{}", short_slot(msg.slot), part_text(msg.look),
                                   open ? "; it waits while this player's hammer has that wall open" : ""));
}

std::string WallSwapShare::dump() const
{
    if (!m_running)
    {
        return {};
    }
    return std::format("wall parts: {} changes sent, {} made here, {} failed, {} places followed from the host", m_sent,
                       m_made, m_failed, m_sync.host_count());
}

} // namespace gsscoop::game
