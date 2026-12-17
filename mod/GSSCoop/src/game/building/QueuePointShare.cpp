#include "QueuePointShare.h"

#include "core/protocol/ActionMessages.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"
#include "HammerEdits.h"
#include "QueueArrows.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "hammer";
constexpr const wchar_t* k_cash_desk = L"CashShop";

} // namespace

void QueuePointShare::install(HookRegistry&)
{
    m_actions.handle(core::k_action_set_queue,
                     [this](core::PlayerId from, core::NetId desk, auto args) { return on_action(from, desk, args); });
}

void QueuePointShare::routes(SyncRouter& router)
{
    router.on<core::QueuePointsMsg>(
        [this](SyncContext&, core::PlayerId, const core::QueuePointsMsg& m) { on_state(m); });
}

void QueuePointShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_running = HammerEdits::check_layout(k_system) && check_queue_layout(k_system);
}

void QueuePointShare::stop()
{
    m_running = false;
    m_sync.clear();
    m_open = FWeakObjectPtr();
    m_closed = FWeakObjectPtr();
    m_closed_at = 0.0;
    m_scan.reset();
    m_incoming.clear();
    m_sent = 0;
    m_made = 0;
    m_failed = 0;
}

void QueuePointShare::update(UWorld*, UObject* pawn, double now)
{
    if (!m_running)
    {
        return;
    }
    UObject* before = m_open.Get();
    UObject* open = hammer_open(pawn).cash_desk;
    if (open != before)
    {
        m_open = FWeakObjectPtr(open);
        if (before)
        {
            // Closed: its queue is read on the next tick, and still counts as this player's.
            m_closed = FWeakObjectPtr(before);
            m_closed_at = now;
            m_scan.reset();
        }
    }
}

void QueuePointShare::tick(SyncContext& ctx)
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
    UObject* open = m_open.Get();
    for (core::NetId id : ctx.entities.ids_of_class(k_cash_desk))
    {
        UObject* desk = ctx.entities.actor(id);
        if (!desk)
        {
            continue;
        }
        // The arrows move while points are placed, so the queue is read once it is closed.
        if (desk == open)
        {
            m_sync.touched(id, ctx.now);
            continue;
        }
        if (desk == m_closed.Get())
        {
            m_sync.touched(id, m_closed_at);
            m_closed = FWeakObjectPtr();
        }
        const auto here = read_queue(desk);
        if (!here || here->empty())
        {
            continue;
        }
        if (m_sync.seen(id, *here, ctx.now))
        {
            report(ctx, id, *here);
        }
        if (host())
        {
            take_incoming(ctx, id, desk, *here);
        }
        else
        {
            follow_host(id, desk, *here);
        }
    }
}

void QueuePointShare::report(SyncContext& ctx, core::NetId id, const Points& points)
{
    const core::QueuePointsMsg msg{id, points};
    if (!msg.valid())
    {
        log_warn(k_system, std::format("this player changed the queue of register {}, but its {} points can't be sent",
                                       id, points.size()));
        return;
    }
    ++m_sent;
    if (host())
    {
        ctx.out.broadcast(msg);
        log_info(k_system,
                 std::format("this player placed {} queue points at register {}; sent to everyone", points.size(), id));
        return;
    }
    m_sync.on_host(id, points); // the host takes it, so it isn't put back
    m_actions.request(
        ctx, core::k_action_set_queue, id, core::encode_queue_arg(points), [id](const core::ActionOutcome& outcome) {
            if (outcome.status != core::ActionStatus::Accepted)
            {
                log_warn(k_system, std::format("the host didn't take the queue of register {} (status {})", id,
                                               static_cast<int>(outcome.status)));
            }
        });
    log_info(k_system, std::format("this player placed {} queue points at register {}; asking the host to make it too",
                                   points.size(), id));
}

bool QueuePointShare::apply(core::NetId id, UObject* desk, const Points& points)
{
    std::string why;
    if (!write_queue(desk, points, why))
    {
        ++m_failed;
        log_warn(k_system, std::format("could not place the queue of register {}: {}", id, why));
        return false;
    }
    m_sync.applying(id, m_now);
    ++m_made;
    return true;
}

// Host: a client's queue, once this player's hammer doesn't have that register's queue open.
void QueuePointShare::take_incoming(SyncContext& ctx, core::NetId id, UObject* desk, const Points& here)
{
    auto it = m_incoming.find(id);
    if (it == m_incoming.end())
    {
        return;
    }
    const Incoming in = std::move(it->second);
    m_incoming.erase(it);
    if (!core::same_value(here, in.points) && !apply(id, desk, in.points))
    {
        ctx.out.to_player(in.from, core::QueuePointsMsg{id, here});
        return;
    }
    ctx.out.broadcast_except(in.from, core::QueuePointsMsg{id, in.points}, core::Channel::Reliable);
    log_info(k_system, std::format("player {} placed {} queue points at register {}; made here and sent to the others",
                                   in.from, in.points.size(), id));
}

void QueuePointShare::follow_host(core::NetId id, UObject* desk, const Points& here)
{
    if (const auto points = m_sync.due(id, here); points && apply(id, desk, *points))
    {
        m_sync.made(id);
        log_info(k_system,
                 std::format("register {} has the host's {} queue points (had {})", id, points->size(), here.size()));
    }
}

void QueuePointShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    std::size_t sent = 0;
    for (core::NetId desk_id : ctx.entities.ids_of_class(k_cash_desk))
    {
        UObject* desk = ctx.entities.actor(desk_id);
        const auto points = desk ? read_queue(desk) : std::nullopt;
        const core::QueuePointsMsg msg{desk_id, points.value_or(Points{})};
        if (msg.valid())
        {
            ctx.out.to_player(id, msg);
            ++sent;
        }
    }
    log_info(k_system, std::format("sent player {} the queue points of {} registers", id, sent));
}

core::ActionReply QueuePointShare::on_action(core::PlayerId from, core::NetId desk, std::span<const std::uint8_t> data)
{
    const auto points = m_running && desk != core::k_no_entity ? core::decode_queue_arg(data) : std::nullopt;
    if (!points)
    {
        return core::ActionReply{core::ActionStatus::BadArgs, {}, {}};
    }
    m_incoming[desk] = Incoming{from, *points};
    m_scan.reset();
    return core::ActionReply{};
}

void QueuePointShare::on_state(const core::QueuePointsMsg& msg)
{
    if (!m_running || host())
    {
        return;
    }
    const auto before = m_sync.host_value(msg.cash_desk);
    m_sync.on_host(msg.cash_desk, msg.points);
    m_scan.reset();
    if (!before || !core::same_value(*before, msg.points))
    {
        log_info(k_system, std::format("the host's register {} has {} queue points", msg.cash_desk, msg.points.size()));
    }
}

std::string QueuePointShare::dump() const
{
    if (!m_running)
    {
        return {};
    }
    return std::format("queue points: {} changes sent, {} made here, {} failed, {} registers followed from the host",
                       m_sent, m_made, m_failed, m_sync.host_count());
}

} // namespace gsscoop::game
