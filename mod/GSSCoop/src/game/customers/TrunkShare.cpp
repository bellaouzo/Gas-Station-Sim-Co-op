#include "TrunkShare.h"

#include "core/protocol/CustomerMessages.h"
#include "core/protocol/TrunkMessages.h"
#include "CustomerShare.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/Notices.h"
#include "game/PlayerActions.h"
#include "TrunkContents.h"

#include <format>
#include <set>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "trunks";
// Runs with Opened set after a successful lockpick (BP_Lockpicking_C) or a lucky pick tool (Picklock_C).
constexpr const char* k_open_mask =
    "/Game/Blueprints/Vehicles/VehicleParts/BackMask/00_MaskBAck.00_MaskBack_C:OpenMask";

std::string describe(const core::TrunkLootMsg& t)
{
    return std::format("{:.2f} money, {} items, {} cards, lock {} with {} picks{}", t.money, t.items.size(),
                       t.cards.size(), t.lock_difficulty, t.lock_picks, t.looted ? ", looted" : "");
}

} // namespace

void TrunkShare::install(HookRegistry& hooks)
{
    m_actions.handle(core::k_action_trunk_loot,
                     [this](core::PlayerId from, core::NetId vehicle, auto) { return on_loot(from, vehicle); });
    m_actions.handle(core::k_action_trunk_lock, [this](core::PlayerId from, core::NetId vehicle, auto args) {
        return on_lock(from, vehicle, args);
    });
    hooks.block(k_open_mask, k_system, [this](HookCall& call) { return on_open(call); });
}

void TrunkShare::routes(SyncRouter& router)
{
    router.on<core::TrunkLootMsg>([this](SyncContext&, core::PlayerId, const core::TrunkLootMsg& m) {
        if (m_show)
        {
            m_client.on_state(m);
        }
    });
    router.on<core::CustomerGoneMsg>([this](SyncContext&, core::PlayerId, const core::CustomerGoneMsg& m) {
        m_client.forget(m.id);
        m_written.erase(m.id);
    });
}

void TrunkShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_show = ctx.role == core::Role::Client && ctx.suppressed;
    m_running = true;
}

void TrunkShare::stop()
{
    m_running = false;
    m_show = false;
    m_host.clear();
    m_client.clear();
    m_written.clear();
    m_to_ask.clear();
    m_poll.reset();
    m_loots = 0;
}

void TrunkShare::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        return;
    }
    for (const core::NetId vehicle : std::exchange(m_to_ask, {}))
    {
        ask(ctx, vehicle);
    }
    if (m_poll.waiting(ctx.now))
    {
        return;
    }
    m_poll.wait(ctx.now);
    if (m_role == core::Role::Host)
    {
        poll_host(ctx);
    }
    else if (m_show)
    {
        write_replicas(ctx);
    }
}

void TrunkShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    for (const auto& trunk : m_host.snapshot())
    {
        ctx.out.to_player(id, trunk);
    }
}

std::string TrunkShare::dump() const
{
    if (!m_running)
    {
        return {};
    }
    return std::format("trunks: {} sent, {} known here, {} looted through the host", m_host.size(), m_client.size(),
                       m_loots);
}

bool TrunkShare::on_open(HookCall& call)
{
    UObject* trunk = call.self();
    if (!m_running || !trunk || !call.get<bool>("Opened").value_or(false))
    {
        return false; // a failed pick runs as before
    }
    if (m_role == core::Role::Host)
    {
        if (const core::NetId vehicle = host_vehicle_of(trunk); vehicle != core::k_no_entity)
        {
            m_host.mark_looted(vehicle);
            log_info(k_system, std::format("the trunk of car {} was looted here", vehicle));
        }
        return false;
    }
    const core::NetId vehicle = m_show ? replica_vehicle_of(trunk) : core::k_no_entity;
    if (vehicle == core::k_no_entity || m_client.take_open(vehicle))
    {
        return false;
    }
    if (m_client.begin_ask(vehicle))
    {
        m_to_ask.push_back(vehicle);
        log_info(k_system, std::format("trunk of car {} opened here; asking the host for its loot", vehicle));
    }
    return true;
}

void TrunkShare::poll_host(SyncContext& ctx)
{
    std::set<core::NetId> live;
    for (const auto& [vehicle, car] : m_customers.host_cars())
    {
        live.insert(vehicle);
        UObject* trunk = trunk_of(car);
        if (!trunk)
        {
            continue;
        }
        if (const auto msg = m_host.observe(read_trunk(trunk, vehicle)))
        {
            ctx.out.broadcast(*msg);
            log_verbose(k_system, std::format("trunk of car {}: {}", vehicle, describe(*msg)));
        }
    }
    m_host.keep_only(live);
}

void TrunkShare::write_replicas(SyncContext& ctx)
{
    for (const core::NetId vehicle : m_client.ids())
    {
        UObject* trunk = replica_trunk(vehicle);
        if (!trunk)
        {
            continue;
        }
        FWeakObjectPtr& written = m_written[vehicle];
        if (written.Get() != trunk)
        {
            m_client.rewrite(vehicle); // a new replica of the car
        }
        if (m_client.dirty(vehicle))
        {
            const core::TrunkLootMsg* state = m_client.find(vehicle);
            if (state && write_trunk(trunk, *state, m_classes))
            {
                m_client.written(vehicle);
                written = FWeakObjectPtr(trunk);
                log_verbose(k_system, std::format("trunk of car {} set to the host's: {}", vehicle, describe(*state)));
            }
            continue;
        }
        if (const auto report = m_client.lock_report(vehicle, read_lock(trunk)))
        {
            log_info(k_system, std::format("lock of car {}'s trunk changed here ({} picks, {}); telling the host",
                                           vehicle, report->picks, report->locked ? "locked" : "open"));
            m_actions.request(ctx, core::k_action_trunk_lock, vehicle, core::encode_trunk_lock(*report), {});
        }
    }
}

void TrunkShare::ask(SyncContext& ctx, core::NetId vehicle)
{
    m_actions.request(ctx, core::k_action_trunk_loot, vehicle, {},
                      [this, vehicle](const core::ActionOutcome& outcome) { on_answer(vehicle, outcome.status); });
}

void TrunkShare::on_answer(core::NetId vehicle, core::ActionStatus status)
{
    m_client.end_ask(vehicle);
    if (!m_running)
    {
        return;
    }
    if (status != core::ActionStatus::Accepted)
    {
        log_info(k_system, std::format("the host kept the loot of car {}'s trunk (status {})", vehicle,
                                       static_cast<int>(status)));
        m_notices.add(status == core::ActionStatus::TimedOut ? "The host did not answer; the trunk stays shut"
                                                             : "Someone already looted this trunk",
                      core::ToastKind::Warning);
        return;
    }
    UObject* trunk = replica_trunk(vehicle);
    m_client.allow_open(vehicle);
    const bool opened = trunk && open_trunk(trunk);
    m_client.take_open(vehicle); // in case the open never reached the hook
    if (!opened)
    {
        log_warn(k_system,
                 std::format("the host gave this player the loot of car {}, but its trunk is gone here", vehicle));
        return;
    }
    ++m_loots;
    log_info(k_system, std::format("looted the trunk of car {} with the host's leave", vehicle));
}

core::ActionReply TrunkShare::on_loot(core::PlayerId from, core::NetId vehicle)
{
    UObject* trunk = m_running && m_role == core::Role::Host ? host_trunk(vehicle) : nullptr;
    if (!trunk)
    {
        return core::ActionReply{core::ActionStatus::Denied, {}, {}};
    }
    const core::TrunkLootMsg current = read_trunk(trunk, vehicle);
    if (!m_host.grant(current))
    {
        log_info(k_system, std::format("player {} asked for the loot of car {}'s trunk; already taken", from, vehicle));
        return core::ActionReply{core::ActionStatus::Denied, {}, {}};
    }
    empty_trunk(trunk);
    ++m_loots;
    log_info(k_system,
             std::format("player {} looted the trunk of car {} ({}); emptied here", from, vehicle, describe(current)));
    return core::ActionReply{};
}

core::ActionReply TrunkShare::on_lock(core::PlayerId from, core::NetId vehicle, std::span<const std::uint8_t> args)
{
    UObject* trunk = m_running && m_role == core::Role::Host ? host_trunk(vehicle) : nullptr;
    const auto reported = core::decode_trunk_lock(args);
    if (!trunk || !reported)
    {
        return core::ActionReply{core::ActionStatus::Denied, {}, {}};
    }
    const core::TrunkLock merged = core::merge_lock(read_lock(trunk), *reported);
    write_lock(trunk, merged);
    log_info(k_system, std::format("player {} picked at car {}'s trunk: {} picks left, {}", from, vehicle, merged.picks,
                                   merged.locked ? "locked" : "open"));
    return core::ActionReply{};
}

UObject* TrunkShare::host_trunk(core::NetId vehicle) const
{
    for (const auto& [id, car] : m_customers.host_cars())
    {
        if (id == vehicle)
        {
            return trunk_of(car);
        }
    }
    return nullptr;
}

UObject* TrunkShare::replica_trunk(core::NetId vehicle) const
{
    UObject* car = m_customers.replica_vehicle(vehicle);
    return car ? trunk_of(car) : nullptr;
}

core::NetId TrunkShare::host_vehicle_of(UObject* trunk) const
{
    for (const auto& [id, car] : m_customers.host_cars())
    {
        if (trunk_of(car) == trunk)
        {
            return id;
        }
    }
    return core::k_no_entity;
}

core::NetId TrunkShare::replica_vehicle_of(UObject* trunk) const
{
    for (const core::NetId vehicle : m_client.ids())
    {
        if (replica_trunk(vehicle) == trunk)
        {
            return vehicle;
        }
    }
    return core::k_no_entity;
}

} // namespace gsscoop::game
