#include "DeliveryShare.h"

#include "core/protocol/ActionMessages.h"
#include "game/customers/CarControls.h"
#include "game/customers/CustomerShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/Notices.h"
#include "game/PlayerActions.h"
#include "game/shop/WarehouseShare.h"
#include "TruckParts.h"

#include <format>
#include <set>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "delivery";
constexpr const char* k_crate_click = "/Game/Blueprints/Items/SupBox_BP.SupBox_BP_C:SimpleInteraction";
constexpr const char* k_door_clicks[] = {
    "/Game/Blueprints/Vehicles/VehicleParts/TruckDoor_L_BP.TruckDoor_L_BP_C:SimpleInteraction",
    "/Game/Blueprints/Vehicles/VehicleParts/TruckDoor_R_BP.TruckDoor_R_BP_C:SimpleInteraction",
};
constexpr const char* k_interact_mode =
    "/Game/Blueprints/Vehicles/ProductsTruck_BP.ProductsTruck_BP_C:VehicleInteractMode";
constexpr const char* k_order = "/Script/GSS2.PC_OrderList:TryOrderProducts";

std::string flags_text(std::uint8_t flags)
{
    return std::format("{}, left door {}, right door {}", flags & core::k_truck_parked ? "parked" : "driving",
                       flags & core::k_truck_door_left ? "open" : "closed",
                       flags & core::k_truck_door_right ? "open" : "closed");
}

} // namespace

void DeliveryShare::install(HookRegistry& hooks)
{
    hooks.block(k_crate_click, k_system, [this](HookCall& call) { return on_crate_click(call); });
    for (const char* path : k_door_clicks)
    {
        hooks.post(path, k_system, [this](HookCall& call) {
            on_door_click(call.self());
            m_poll_now = true; // the host's own door goes out on the next tick
        });
    }
    hooks.post(k_interact_mode, k_system, [this](HookCall& call) {
        if (m_running && m_role == core::Role::Host && call.self())
        {
            m_parked[handle_of(call.self())] = call.get<bool>("bEnable").value_or(false);
            m_poll_now = true;
        }
    });
    hooks.block(k_order, k_system, [this](HookCall& call) {
        if (!m_running)
        {
            return false;
        }
        if (m_role == core::Role::Host)
        {
            m_probe.before(m_orders.game_state(m_now), m_now, "TryOrderProducts");
            return false;
        }
        if (!client_active() || !m_orders.on_order(call.self(), m_client.truck_on_road(), m_now))
        {
            return false;
        }
        m_notices.add("Order refused: the delivery truck is still on its way", core::ToastKind::Warning);
        return true;
    });
    hooks.post(k_order, k_system, [this](HookCall&) {
        if (m_running && m_role == core::Role::Host)
        {
            m_probe.after();
        }
    });
    m_actions.handle(core::k_action_take_pallet,
                     [this](core::PlayerId from, core::NetId truck, auto) { return on_take(from, truck); });
}

void DeliveryShare::routes(SyncRouter& router)
{
    router.on<core::DeliveryTruckMsg>(
        [this](SyncContext&, core::PlayerId, const core::DeliveryTruckMsg& m) { on_state(m); });
    router.on<core::TruckDoorMsg>([this](SyncContext&, core::PlayerId, const core::TruckDoorMsg& m) { on_door(m); });
    router.on<core::PalletDoneMsg>(
        [this](SyncContext&, core::PlayerId from, const core::PalletDoneMsg& m) { on_pallet_done(from, m); });
    router.on<core::DeliveryComingMsg>(
        [this](SyncContext&, core::PlayerId, const core::DeliveryComingMsg& m) { on_coming(m); });
    router.on<core::DeliveryOrderMsg>([this](SyncContext& ctx, core::PlayerId from, const core::DeliveryOrderMsg& m) {
        if (m_running)
        {
            m_orders.on_forwarded(ctx, from, m);
        }
    });
}

void DeliveryShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = true;
    m_show = ctx.role == core::Role::Client && ctx.suppressed;
    m_now = ctx.now;
    m_orders.start(ctx.role);
}

void DeliveryShare::stop()
{
    if (m_running && m_show)
    {
        m_status.clear(m_orders.game_state(m_now));
    }
    if (m_running && m_role == core::Role::Host)
    {
        // The carriers' games go back to the menu without them, so the goods would be in nobody's world.
        for (const auto& cargo : m_host.release_everyone())
        {
            log_info(k_system, "the session ended while a client carried a pallet");
            give_back(core::k_no_entity, cargo, false);
        }
    }
    if (m_running && m_role == core::Role::Client)
    {
        for (auto& [id, a] : m_applied)
        {
            if (UObject* actor = a.actor.Get())
            {
                set_counts(truck_parts(actor).cargo, {});
            }
        }
    }
    m_running = false;
    m_show = false;
    m_host.clear();
    m_client.clear();
    m_orders.stop();
    m_probe.clear();
    m_trucks.clear();
    m_parked.clear();
    m_applied.clear();
    m_ask.reset();
    m_carry.reset();
    m_expect_until = 0.0;
    m_outgoing.clear();
    m_queued = 0;
    m_hold.clear();
    m_poll_now = false;
}

std::string DeliveryShare::dump() const
{
    std::string out = m_orders.dump();
    if (m_host.carried())
    {
        out += std::format("{}{} pallets still carried by clients", out.empty() ? "" : "; ", m_host.carried());
    }
    return out;
}

std::string DeliveryShare::unsaved() const
{
    const std::size_t n = m_running && m_role == core::Role::Host ? m_host.carried() : 0;
    return n ? std::format("{} delivery pallet{}", n, n == 1 ? "" : "s") : std::string();
}

void DeliveryShare::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        return;
    }
    m_now = ctx.now;
    for (const auto& msg : m_outgoing.take())
    {
        ctx.out.to_host(msg);
    }
    if (m_role == core::Role::Host)
    {
        m_probe.tick(ctx.now);
    }
    if (m_role == core::Role::Host || client_active())
    {
        m_orders.tick(ctx);
    }
    if (m_ask && !m_ask->sent)
    {
        ask(ctx);
    }
    watch_pallet(ctx.now);
    // A change a hook or a message just announced is handled now, without moving the regular poll.
    if (!std::exchange(m_poll_now, false))
    {
        if (m_poll.waiting(ctx.now))
        {
            return;
        }
        m_poll.wait(ctx.now);
    }
    if (m_role == core::Role::Host)
    {
        poll_trucks(ctx);
    }
    else if (client_active())
    {
        apply_trucks();
        show_status();
    }
}

void DeliveryShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    for (const auto& msg : m_host.snapshot())
    {
        ctx.out.to_player(id, msg);
    }
    ctx.out.to_player(id, core::DeliveryComingMsg{m_queued});
}

void DeliveryShare::on_left(SyncContext&, core::PlayerId id)
{
    if (!m_running || m_role != core::Role::Host)
    {
        return;
    }
    for (const auto& cargo : m_host.release_all(id))
    {
        log_info(k_system, std::format("player {} left while carrying a pallet", id));
        give_back(core::k_no_entity, cargo, false);
    }
}

void DeliveryShare::poll_trucks(SyncContext& ctx)
{
    std::set<core::NetId> live;
    for (const auto& [id, car] : m_customers.host_cars())
    {
        if (!is_products_truck(car))
        {
            continue;
        }
        live.insert(id);
        if (!m_trucks.contains(id))
        {
            m_parked.erase(handle_of(car)); // a new truck can reuse a gone one's address
            log_info(k_system, std::format("products truck {} is on its way", id));
        }
        m_trucks[id] = FWeakObjectPtr(car);
        const TruckParts parts = truck_parts(car);
        const core::TruckState state{
            static_cast<std::uint8_t>((parked(car, id) ? core::k_truck_parked : 0) | open_doors(parts)),
            read_counts(parts.cargo)};
        if (auto msg = m_host.observe(id, state))
        {
            log_info(k_system,
                     std::format("truck {}: {}; cargo {}", id, flags_text(state.flags), describe(state.cargo)));
            ctx.out.broadcast(std::move(*msg));
        }
    }
    for (auto& msg : m_host.drop_missing(live))
    {
        log_info(k_system, std::format("products truck {} is gone", msg.truck));
        m_trucks.erase(msg.truck);
        ctx.out.broadcast(msg);
    }
    report_queue(ctx);
}

// What the host's own PC shows before the vehicle spawns.
void DeliveryShare::report_queue(SyncContext& ctx)
{
    const std::uint8_t queued = queued_kinds(m_orders.game_state(m_now));
    if (queued == m_queued)
    {
        return;
    }
    m_queued = queued;
    log_info(k_system, std::format("delivery queue: {}", core::queue_text(queued)));
    ctx.out.broadcast(core::DeliveryComingMsg{queued});
}

// The hook only sees VehicleInteractMode calls made during the session.
bool DeliveryShare::parked(UObject* truck, core::NetId id)
{
    const core::EntityHandle handle = handle_of(truck);
    if (const auto it = m_parked.find(handle); it != m_parked.end())
    {
        return it->second;
    }
    const std::optional<bool> mode = interact_mode(truck);
    m_parked[handle] = mode.value_or(false);
    if (!mode)
    {
        log_warn(k_system, std::format("truck {}: GetVehicleInteractMode can't be called; counted as driving", id));
    }
    else if (*mode)
    {
        log_info(k_system, std::format("products truck {} is already parked", id));
    }
    return m_parked[handle];
}

core::ActionReply DeliveryShare::on_take(core::PlayerId from, core::NetId truck)
{
    const auto it = m_trucks.find(truck);
    UObject* actor = m_running && it != m_trucks.end() ? it->second.Get() : nullptr;
    if (!actor)
    {
        return core::ActionReply{core::ActionStatus::Denied};
    }
    const TruckParts parts = truck_parts(actor);
    const core::StockCounts cargo = read_counts(parts.cargo);
    if (!m_host.grant(truck, from, cargo))
    {
        log_info(k_system, std::format("player {} asked for the pallet of truck {}, but {}", from, truck,
                                       cargo.empty() ? "it is already unloaded"
                                                     : std::format("player {} has it", m_host.carrier(truck))));
        return core::ActionReply{core::ActionStatus::Denied};
    }
    if (!remove_counts(parts.cargo, cargo) || !read_counts(parts.cargo).empty())
    {
        set_counts(parts.cargo, cargo);
        m_host.finish(truck, from);
        log_error(k_system,
                  std::format("could not take the goods out of truck {}; player {} gets no pallet", truck, from));
        return core::ActionReply{core::ActionStatus::Denied};
    }
    refresh_crate(parts);
    m_poll_now = true;
    log_info(k_system, std::format("player {} takes the pallet of truck {} ({}); the truck is empty now", from, truck,
                                   describe(cargo)));
    core::ActionReply reply;
    reply.data = core::encode(core::truck_msg(truck, core::TruckState{0, cargo}));
    return reply;
}

void DeliveryShare::on_door(const core::TruckDoorMsg& msg)
{
    const auto it = m_trucks.find(msg.truck);
    UObject* actor = m_running && it != m_trucks.end() ? it->second.Get() : nullptr;
    UObject* door = actor ? truck_parts(actor).doors[msg.door] : nullptr;
    const auto open = door_open(door);
    if (open && *open != msg.open)
    {
        toggle_door(door);
        m_poll_now = true;
        log_info(k_system, std::format("a client {} the {} door of truck {}", msg.open ? "opened" : "closed",
                                       msg.door == 0 ? "left" : "right", msg.truck));
    }
}

void DeliveryShare::on_pallet_done(core::PlayerId from, const core::PalletDoneMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const auto cargo = m_host.finish(msg.truck, from);
    if (!cargo)
    {
        return;
    }
    if (msg.dropped)
    {
        // The carrier's game has the goods already, but its warehouse poll keeps them out of the deltas, so
        // they count once whether this or the carrier leaving comes first.
        log_info(k_system,
                 std::format("player {} dropped the pallet of truck {}; the host counts it", from, msg.truck));
        give_back(msg.truck, *cargo, false);
        return;
    }
    log_info(k_system, std::format("player {} got no pallet from truck {}; taking the goods back", from, msg.truck));
    give_back(msg.truck, *cargo, true);
}

void DeliveryShare::give_back(core::NetId truck, const core::StockCounts& cargo, bool to_truck)
{
    const auto it = m_trucks.find(truck);
    UObject* actor = to_truck && it != m_trucks.end() ? it->second.Get() : nullptr;
    if (actor)
    {
        const TruckParts parts = truck_parts(actor);
        if (add_counts(parts.cargo, cargo))
        {
            refresh_crate(parts);
            log_info(k_system, std::format("{} back on truck {}", describe(cargo), truck));
            return;
        }
    }
    if (add_counts(find_warehouse(), cargo))
    {
        log_info(k_system, std::format("{} went straight into the warehouse", describe(cargo)));
        return;
    }
    log_error(k_system, std::format("could not place {} anywhere; those goods are lost", describe(cargo)));
}

} // namespace gsscoop::game
