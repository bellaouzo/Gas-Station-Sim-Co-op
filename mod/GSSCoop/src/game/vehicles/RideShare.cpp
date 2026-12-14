#include "RideShare.h"

#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/Notices.h"
#include "game/PlayerActions.h"
#include "game/players/PuppetManager.h"
#include "PlayerVehicles.h"
#include "VehicleShare.h"

#include <format>
#include <optional>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::UObject;

constexpr const char* k_system = "vehicles";
constexpr const char* k_interact_key =
    "/Game/Blueprints/PlayerCharacter_BP.PlayerCharacter_BP_C:InpActEvt_Interaction_F_K2Node_InputActionEvent_17";

std::string name_of(UObject* obj)
{
    return obj ? narrow(obj->GetName()) : std::string{"a vehicle"};
}

std::string rides_text(const std::vector<core::RideSeat>& rides)
{
    std::string out;
    for (const core::RideSeat& r : rides)
    {
        out += std::format("{}{}:{}:{}", out.empty() ? "" : ", ", r.vehicle, r.seat, r.player);
    }
    return out;
}

} // namespace

void RideShare::install(HookRegistry& hooks)
{
    // The same Blueprint event the seat lock blocks: PossesPlayerVehicle is called straight from its bytecode.
    hooks.block(k_interact_key, k_system, [this](HookCall& call) { return on_interact(call); });
    m_actions.handle(core::k_action_ride, [this](core::PlayerId from, core::NetId vehicle, auto args) {
        return on_ask(from, vehicle, args);
    });
}

void RideShare::routes(SyncRouter& router)
{
    router.on<core::RideSeatsMsg>([this](SyncContext&, core::PlayerId, const core::RideSeatsMsg& m) {
        if (m_running && m_role == core::Role::Client && m_table.assign(m.rides))
        {
            m_wish.heard(m_table.ride_of(m_local));
        }
    });
}

void RideShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_entities = &ctx.entities;
    m_local = ctx.session.local_id();
    m_running = true;
}

void RideShare::stop()
{
    put_down(true);
    for (const core::PlayerId player : m_carried)
    {
        m_puppets.ride(player, nullptr, {});
    }
    m_carried.clear();
    m_table.clear();
    m_wish.clear();
    m_dirty = false;
    m_running = false;
    m_entities = nullptr;
}

UObject* RideShare::vehicle_actor(core::NetId id) const
{
    UObject* vehicle = m_entities ? m_entities->actor(id) : nullptr;
    return live_actor(vehicle) ? vehicle : nullptr;
}

UObject* RideShare::target_vehicle(UObject* character) const
{
    UObject* controller = actor_field(character, STR("Controller"));
    // As in StationLocks: which of the two the game's interaction picks isn't known.
    for (UObject* target : {actor_field(character, STR("DisplayedActor")),
                            controller ? actor_field(controller, STR("PlayerOverlapActor")) : nullptr})
    {
        if (target && is_player_vehicle(target))
        {
            return target;
        }
    }
    return nullptr;
}

bool RideShare::on_interact(HookCall& call)
{
    if (!m_running || !m_entities || m_local == core::k_no_player)
    {
        return false;
    }
    const auto mine = m_table.ride_of(m_local);
    if (m_mine.on() || (mine && !m_wish.leaving()))
    {
        step_off("pressed the interact key");
        return true;
    }
    if (m_wish.waiting_on())
    {
        return true;
    }
    UObject* target = target_vehicle(call.self());
    const core::NetId id = target ? m_entities->id_of(target) : core::k_no_entity;
    const core::PlayerId driver = id != core::k_no_entity ? m_vehicles.driver_of(id) : core::k_no_player;
    if (driver == core::k_no_player || driver == m_local)
    {
        return false;
    }
    m_wish.ask_on(id);
    log_info(k_system, std::format("asking to ride along on {} (player {} drives it)", name_of(target), driver));
    return true;
}

core::ActionReply RideShare::on_ask(core::PlayerId from, core::NetId vehicle, std::span<const std::uint8_t> args)
{
    const auto on = core::decode_ride_ask(args);
    if (!on)
    {
        return {core::ActionStatus::BadArgs};
    }
    if (!m_running)
    {
        return {core::ActionStatus::Denied, core::Bytes{static_cast<std::uint8_t>(core::RideRefusal::NoVehicle)}};
    }
    if (!*on)
    {
        if (m_table.leave(from))
        {
            m_dirty = true;
            log_info(k_system, std::format("player {} got off vehicle {}", from, vehicle));
        }
        return {};
    }
    UObject* actor = vehicle_actor(vehicle);
    const core::RideBoard board = m_table.board(from, vehicle, m_vehicles.driver_of(vehicle), actor != nullptr);
    if (board.refusal != core::RideRefusal::None)
    {
        log_info(k_system, std::format("player {} can't ride along on {}: {}", from, name_of(actor),
                                       core::ride_refusal_text(board.refusal)));
        return {core::ActionStatus::Denied, core::Bytes{static_cast<std::uint8_t>(board.refusal)}};
    }
    m_dirty = m_dirty || board.changed;
    log_info(k_system, std::format("player {} rides along on {}, spot {}", from, name_of(actor), board.seat));
    return {core::ActionStatus::Accepted, core::Bytes{board.seat}};
}

void RideShare::asked(core::NetId vehicle, bool on, core::ActionStatus status, const core::Bytes& data)
{
    m_wish.answered();
    if (!m_running || !on || status == core::ActionStatus::Accepted)
    {
        return;
    }
    const auto refusal = status == core::ActionStatus::Denied && data.size() == 1
                             ? static_cast<core::RideRefusal>(data[0])
                             : core::RideRefusal::NoVehicle;
    const char* why = status == core::ActionStatus::TimedOut ? "the host did not answer" : ride_refusal_text(refusal);
    log_info(k_system, std::format("can't ride along on vehicle {}: {}", vehicle, why));
    m_notices.add(std::format("Can't ride along: {}", why));
}

void RideShare::send_ask(SyncContext& ctx)
{
    const auto ask = m_wish.take(ctx.now);
    if (!ask)
    {
        return;
    }
    if (ctx.role == core::Role::Client)
    {
        m_actions.request(ctx, core::k_action_ride, ask->vehicle, core::encode_ride_ask(ask->on),
                          [this, vehicle = ask->vehicle, on = ask->on](const core::ActionOutcome& outcome) {
                              asked(vehicle, on, outcome.status, outcome.data);
                          });
        return;
    }
    const core::ActionReply reply = on_ask(m_local, ask->vehicle, core::encode_ride_ask(ask->on));
    asked(ask->vehicle, ask->on, reply.status, reply.data);
}

void RideShare::settle()
{
    const std::vector<core::RideSeat> rides = m_table.rides();
    for (const core::RideSeat& r : rides)
    {
        if (!vehicle_actor(r.vehicle))
        {
            if (m_table.drop_vehicle(r.vehicle))
            {
                m_dirty = true;
                log_info(k_system, std::format("vehicle {} is gone; everyone riding it got off", r.vehicle));
            }
        }
        else if (m_table.settle(r.vehicle, m_vehicles.driver_of(r.vehicle)))
        {
            m_dirty = true;
            log_info(k_system,
                     std::format("player {} drives vehicle {} now, so no longer rides it", r.player, r.vehicle));
        }
    }
}

void RideShare::tick(SyncContext& ctx)
{
    m_local = ctx.session.local_id();
    m_entities = &ctx.entities;
    if (!m_running)
    {
        return;
    }
    const bool host = ctx.role == core::Role::Host;
    if (host)
    {
        settle();
    }
    send_ask(ctx);
    if (host && m_dirty)
    {
        ctx.out.broadcast(core::RideSeatsMsg{m_table.rides()});
        m_dirty = false;
    }
    m_wish.heard(m_table.ride_of(m_local));
}

void RideShare::update(RC::Unreal::UWorld*, UObject* pawn, double)
{
    if (!m_running || !m_entities)
    {
        return;
    }
    carry_local(pawn);
    carry_puppets();
}

void RideShare::put_down(bool step_aside)
{
    if (!m_mine.on())
    {
        return;
    }
    UObject* vehicle = m_mine.vehicle.Get();
    std::optional<core::Vec3> at;
    if (step_aside && live_actor(vehicle))
    {
        at = vehicle_point(vehicle, core::ride_exit(m_mine_seat.seat));
    }
    get_off(m_mine, at);
    m_mine_seat = core::RideSeat{};
}

void RideShare::step_off(const char* why)
{
    const auto mine = m_table.ride_of(m_local);
    const core::NetId vehicle = m_mine.on() ? m_mine_seat.vehicle : mine ? mine->vehicle : core::k_no_entity;
    log_info(k_system, std::format("got off vehicle {} ({})", vehicle, why));
    put_down(true);
    if (vehicle != core::k_no_entity)
    {
        m_wish.ask_off(vehicle);
    }
}

void RideShare::carry_local(UObject* pawn)
{
    const auto mine = m_wish.leaving() ? std::nullopt : m_table.ride_of(m_local);
    UObject* vehicle = mine ? vehicle_actor(mine->vehicle) : nullptr;
    if (mine && !vehicle)
    {
        step_off("the vehicle is gone here");
        return;
    }
    UObject* character = pawn && !is_player_vehicle(pawn) ? pawn : nullptr;
    const bool same =
        mine && m_mine.actor.Get() == character && m_mine.vehicle.Get() == vehicle && m_mine_seat == *mine;
    if (m_mine.on() && !same)
    {
        // The host moved this player to another spot or took them off, or the character was replaced.
        put_down(!mine);
    }
    if (!mine || m_mine.on() || !character)
    {
        return;
    }
    const core::Vec3 spot = core::ride_spot(mine->seat);
    if (!get_on(character, vehicle, spot, false, m_mine))
    {
        step_off("could not put the character on it");
        return;
    }
    m_mine_seat = *mine;
    log_info(k_system, std::format("riding along on {}, spot {}, feet at {:.0f} {:.0f} {:.0f} in the vehicle",
                                   name_of(vehicle), mine->seat, spot.x, spot.y, spot.z));
    m_notices.add("Riding along. Press the interact key again to get off.");
}

void RideShare::carry_puppets()
{
    std::set<core::PlayerId> carried;
    for (const core::RideSeat& r : m_table.rides())
    {
        UObject* vehicle = r.player != m_local ? vehicle_actor(r.vehicle) : nullptr;
        if (!vehicle)
        {
            continue;
        }
        m_puppets.ride(r.player, vehicle, core::ride_spot(r.seat));
        carried.insert(r.player);
    }
    for (const core::PlayerId player : m_carried)
    {
        if (!carried.contains(player))
        {
            m_puppets.ride(player, nullptr, {});
        }
    }
    m_carried = std::move(carried);
}

void RideShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (m_running && ctx.role == core::Role::Host && !m_table.empty())
    {
        ctx.out.to_player(id, core::RideSeatsMsg{m_table.rides()});
    }
}

void RideShare::on_left(SyncContext& ctx, core::PlayerId id)
{
    if (m_running && m_table.leave(id))
    {
        m_dirty = m_dirty || ctx.role == core::Role::Host;
        log_info(k_system, std::format("player {} left the game; no longer rides along", id));
    }
    m_carried.erase(id);
}

void RideShare::dump_state(std::vector<std::string>& out, double) const
{
    out.push_back(std::format("rides: [{}] (vehicle:spot:player), this player {}{}", rides_text(m_table.rides()),
                              m_mine.on() ? std::format("rides vehicle {}", m_mine_seat.vehicle) : "walks",
                              m_wish.leaving() ? ", getting off" : ""));
}

} // namespace gsscoop::game
