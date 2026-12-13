#include "core/protocol/ActionMessages.h"
#include "core/protocol/DeliveryMessages.h"
#include "core/protocol/Protocol.h"
#include "core/ScopedSet.h"
#include "DeliveryShare.h"
#include "game/customers/CarControls.h"
#include "game/customers/CustomerShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"
#include "game/shop/WarehouseShare.h"
#include "TruckParts.h"

#include <format>
#include <Unreal/UObject.hpp>
#include <utility>
#include <variant>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "delivery";
constexpr double k_settle_time = 5.0; // after the drop, for the warehouse poll to see the goods arrive
constexpr std::uint8_t k_door_bits[] = {core::k_truck_door_left, core::k_truck_door_right};

} // namespace

bool DeliveryShare::client_active() const
{
    return m_running && m_role == core::Role::Client && m_show && m_customers.showing_replicas();
}

void DeliveryShare::on_state(const core::DeliveryTruckMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const core::TruckState* before = m_client.find(msg.truck);
    const std::uint8_t old_flags = before ? before->flags : 0;
    const bool known = before != nullptr;
    m_client.on_state(msg);
    if (msg.flags & core::k_truck_gone)
    {
        m_applied.erase(msg.truck);
        log_info(k_system, std::format("host truck {} is gone", msg.truck));
    }
    else if (!known || old_flags != msg.flags)
    {
        log_info(k_system, std::format("host truck {}: {}, {} items in its crate", msg.truck,
                                       msg.flags & core::k_truck_parked ? "parked" : "driving",
                                       core::total(core::counts_of(msg.cargo))));
    }
}

void DeliveryShare::on_coming(const core::DeliveryComingMsg& msg)
{
    if (m_running && msg.queued != m_queued)
    {
        m_queued = msg.queued;
        log_info(k_system, std::format("host's delivery queue: products truck {}, fuel tanker {}",
                                       m_queued & core::k_coming_products ? "queued" : "not queued",
                                       m_queued & core::k_coming_fuel ? "queued" : "not queued"));
    }
}

void DeliveryShare::show_status()
{
    const std::uint8_t wanted = core::coming_kinds(m_queued, m_client, m_customers.roster(), m_customers.tasks());
    m_status.apply(m_orders.game_state(m_now), m_hold.update(wanted, m_now));
}

void DeliveryShare::apply_trucks()
{
    for (const auto& [id, state] : m_client.trucks())
    {
        UObject* actor = m_customers.replica_vehicle(id);
        if (!actor)
        {
            continue; // shown once the replica spawns
        }
        Applied& a = m_applied[id];
        if (a.actor.Get() != actor)
        {
            a = Applied{FWeakObjectPtr(actor)};
        }
        apply_truck(id, state, a, truck_parts(actor));
    }
    std::erase_if(m_applied, [this](const auto& entry) { return !m_client.find(entry.first); });
}

void DeliveryShare::apply_truck(core::NetId id, const core::TruckState& state, Applied& a, const TruckParts& parts)
{
    const bool parked = state.flags & core::k_truck_parked;
    if (parked != a.parked)
    {
        // Lets players use the doors and the crate, as when the host's driver parks.
        park_replica(parts.truck, parked);
        a.parked = parked;
        log_info(k_system, std::format("truck {} {}", id, parked ? "parked: doors and crate usable" : "drives off"));
    }
    for (int d = 0; d < 2; ++d)
    {
        const bool want = state.flags & k_door_bits[d];
        const auto shown = door_open(parts.doors[d]);
        if (!a.seen && shown)
        {
            a.doors[d] = *shown;
        }
        if (want != a.doors[d])
        {
            if (shown && *shown != want)
            {
                toggle_door(parts.doors[d]);
            }
            a.doors[d] = want;
        }
    }
    if (!a.seen || a.cargo != state.cargo)
    {
        if (!set_counts(parts.cargo, state.cargo))
        {
            log_warn(k_system, std::format("truck {}: could not show its cargo ({})", id, describe(state.cargo)));
        }
        refresh_crate(parts);
        a.cargo = state.cargo;
    }
    a.seen = true;
}

core::NetId DeliveryShare::replica_of(UObject* part, int* door) const
{
    for (const auto& [id, a] : m_applied)
    {
        UObject* actor = a.actor.Get();
        if (!actor || !part)
        {
            continue;
        }
        const TruckParts parts = truck_parts(actor);
        for (int d = 0; d < 2; ++d)
        {
            if (parts.doors[d] == part)
            {
                if (door)
                {
                    *door = d;
                }
                return id;
            }
        }
        if (parts.crate == part)
        {
            return id;
        }
    }
    return core::k_no_entity;
}

void DeliveryShare::on_door_click(UObject* door_actor)
{
    if (!client_active())
    {
        return;
    }
    int door = -1;
    const core::NetId id = replica_of(door_actor, &door);
    if (id == core::k_no_entity || door < 0)
    {
        return;
    }
    // The click already moved the door here; the host does the same and tells everyone.
    Applied& a = m_applied[id];
    a.doors[door] = !a.doors[door];
    m_outgoing.push(core::TruckDoorMsg{id, static_cast<std::uint8_t>(door), a.doors[door]});
    log_info(k_system, std::format("{} the {} door of truck {}", a.doors[door] ? "opened" : "closed",
                                   door == 0 ? "left" : "right", id));
}

// The game would build the pallet from this replica's copy of the cargo, which only the host may hand
// out. The click waits for the host's answer, and on a grant the same interaction runs again here.
bool DeliveryShare::on_crate_click(HookCall& call)
{
    if (!client_active() || m_passing)
    {
        return false;
    }
    const core::NetId id = replica_of(call.self(), nullptr);
    if (id == core::k_no_entity)
    {
        return false;
    }
    if (m_carry)
    {
        log_info(k_system, "already carrying a pallet");
        return true;
    }
    if (!m_ask)
    {
        Ask ask;
        ask.truck = id;
        ask.pawn = FWeakObjectPtr(call.get<UObject*>("Pawn").value_or(nullptr));
        ask.component = FWeakObjectPtr(call.get<UObject*>("UPrimitiveComponent").value_or(nullptr));
        m_ask = ask;
        log_info(k_system, std::format("asking the host for the pallet of truck {}", id));
    }
    return true;
}

void DeliveryShare::ask(SyncContext& ctx)
{
    m_ask->sent = true;
    m_actions.request(ctx, core::k_action_take_pallet, m_ask->truck, {},
                      [this](const core::ActionOutcome& outcome) { on_answer(outcome); });
}

void DeliveryShare::on_answer(const core::ActionOutcome& outcome)
{
    const std::optional<Ask> ask = std::exchange(m_ask, std::nullopt);
    if (!ask || !m_running)
    {
        return;
    }
    if (outcome.status != core::ActionStatus::Accepted)
    {
        log_info(k_system, std::format("no pallet from truck {}: {}", ask->truck,
                                       outcome.status == core::ActionStatus::TimedOut
                                           ? "the host did not answer"
                                           : "another player took it or it is unloaded"));
        return;
    }
    const auto decoded = core::decode(outcome.data);
    const auto* granted = decoded ? std::get_if<core::DeliveryTruckMsg>(&*decoded) : nullptr;
    UObject* truck = m_customers.replica_vehicle(ask->truck);
    UObject* pawn = ask->pawn.Get();
    const TruckParts parts = truck_parts(truck);
    UObject* pallet = nullptr;
    if (granted && parts.crate && parts.cargo && pawn)
    {
        const core::StockCounts cargo = core::counts_of(granted->cargo);
        set_counts(parts.cargo, cargo);
        refresh_crate(parts);
        FunctionCall interact(parts.crate, STR("SimpleInteraction"));
        if (interact.set<UObject*>("Pawn", pawn) && interact.set<UObject*>("UPrimitiveComponent", ask->component.Get()))
        {
            core::ScopedSet passing(m_passing, true);
            interact.invoke();
        }
        pallet = held_actor(pawn);
        if (pallet && is_a(pallet, L"LiftBox_C"))
        {
            m_carry = Carry{ask->truck, FWeakObjectPtr(pallet)};
            m_applied[ask->truck].cargo = {};
            end_expected();
            m_warehouse.expect_gain(cargo);
            log_info(k_system, std::format("carrying the pallet of truck {}: {}", ask->truck, describe(cargo)));
            return;
        }
        set_counts(parts.cargo, {});
        refresh_crate(parts);
    }
    m_applied[ask->truck].seen = false;
    m_outgoing.push(core::PalletDoneMsg{ask->truck, false});
    log_warn(k_system, std::format("the host gave this player the pallet of truck {}, but it could not be made here; "
                                   "the host takes the goods back",
                                   ask->truck));
}

// The host puts the goods into the shared warehouse itself, so the drop's gain here is never sent as a
// warehouse delta: a carrier leaving at any point leaves them counted once.
void DeliveryShare::watch_pallet(double now)
{
    if (m_expect_until > 0.0 && now >= m_expect_until)
    {
        end_expected();
    }
    if (!m_carry || m_carry->pallet.Get())
    {
        return;
    }
    // Right-click puts the pallet back in the truck: the goods are in the replica's crate again, not stored.
    const TruckParts parts = truck_parts(m_customers.replica_vehicle(m_carry->truck));
    const core::StockCounts returned = parts.cargo ? read_counts(parts.cargo) : core::StockCounts{};
    if (!returned.empty())
    {
        set_counts(parts.cargo, {});
        refresh_crate(parts);
        m_applied[m_carry->truck].seen = false;
        m_outgoing.push(core::PalletDoneMsg{m_carry->truck, false});
        log_info(k_system, std::format("the pallet of truck {} went back into the truck ({}); the host puts it back "
                                       "on its truck",
                                       m_carry->truck, describe(returned)));
        m_carry.reset();
        end_expected();
        return;
    }
    m_outgoing.push(core::PalletDoneMsg{m_carry->truck, true});
    log_info(k_system,
             std::format("the pallet of truck {} is gone; the host puts its goods into the warehouse", m_carry->truck));
    m_carry.reset();
    m_expect_until = now + k_settle_time;
}

void DeliveryShare::end_expected()
{
    m_expect_until = 0.0;
    const core::StockCounts left = m_warehouse.end_expected();
    if (!left.empty())
    {
        log_info(k_system, std::format("{} of the last pallet never showed up in this warehouse; the host's count "
                                       "stands",
                                       describe(left)));
    }
}

} // namespace gsscoop::game
