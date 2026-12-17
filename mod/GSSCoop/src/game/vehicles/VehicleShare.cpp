#include "VehicleShare.h"

#include "core/DumpText.h"
#include "EngineLooks.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/players/PuppetManager.h"
#include "game/shop/StationLocks.h"
#include "PlayerVehicles.h"
#include "WheelAnim.h"

#include <format>
#include <string>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::FWeakObjectPtr;
using RC::Unreal::UObject;

constexpr const char* k_system = "vehicles";
constexpr const char* k_reset_button =
    "/Game/Blueprints/SpawnHelpers/DiggerResetButton_BP.DiggerResetButton_BP_C:SimpleInteraction";

std::string name_of(UObject* obj)
{
    return obj ? narrow(obj->GetName()) : std::string{"a vehicle"};
}

core::Pose pose_of(const core::VehiclePoseMsg& msg)
{
    return core::Pose{msg.pos, msg.rot, {}};
}

core::Pose arm_of(const core::VehiclePoseMsg& msg)
{
    return core::Pose{core::Vec3{msg.hold, msg.target_hold, 0.f}, {}, {}};
}

} // namespace

void VehicleShare::install(HookRegistry& hooks)
{
    // The button runs the native ResetDigger straight from its bytecode, so the button is what can be skipped.
    hooks.block(k_reset_button, k_system, [this](HookCall&) { return reset_pressed(); });
    m_effects.install(hooks);
}

void VehicleShare::routes(SyncRouter& router)
{
    // On a client, the host relays every player's pose and names the player in it.
    router.on<core::VehiclePoseMsg>([this](SyncContext& ctx, core::PlayerId from, const core::VehiclePoseMsg& m) {
        on_pose(ctx, ctx.role == core::Role::Host ? from : m.sender, m);
    });
}

void VehicleShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_entities = &ctx.entities;
    m_locks = &m_lock_table;
    m_local = ctx.session.local_id();
    m_running = true;
    check_wheel_layout(k_system); // without it, wheels of a driven vehicle stand still
}

void VehicleShare::stop()
{
    m_effects.clear();
    for (const core::PlayerId player : m_seated)
    {
        m_puppets.seat(player, nullptr);
    }
    m_seated.clear();
    for (const auto& [id, weak] : m_held)
    {
        if (UObject* vehicle = weak.Get(); live_actor(vehicle))
        {
            let_drive(vehicle);
        }
    }
    m_running = false;
    m_entities = nullptr;
    m_locks = nullptr;
    m_vehicles.clear();
    m_mine.clear();
    m_outgoing.clear();
    m_reset_pending = false;
    m_drivers.clear();
    m_seats.clear();
    m_shown.clear();
    m_held.clear();
    m_scan.reset();
    m_read.reset();
}

bool VehicleShare::reset_pressed()
{
    if (!m_running || !m_locks)
    {
        return false;
    }
    for (const core::NetId id : m_vehicles)
    {
        const core::PlayerId holder = m_locks->holder(id);
        if ((holder != core::k_no_player && holder != m_local) || m_shown.contains(id))
        {
            log_info(k_system, std::format("reset button skipped: player {} is driving or parking vehicle {}",
                                           holder != core::k_no_player ? holder : m_shown.at(id).driver, id));
            return true;
        }
    }
    m_reset_pending = true;
    return false;
}

void VehicleShare::find_vehicles(double now)
{
    if (!m_scan.due(now))
    {
        return;
    }
    m_vehicles = m_entities->ids_of_class(L"PlayerVehicle");
}

void VehicleShare::update(RC::Unreal::UWorld*, UObject*, double now)
{
    if (!m_running || !m_entities)
    {
        return;
    }
    find_vehicles(now);
    if (m_read.due(now))
    {
        read_mine(now);
    }
    for (const core::NetId id : m_drivers.expire(now))
    {
        log_info(k_system, std::format("nothing heard about vehicle {} for a while; it stays where it was", id));
        stop_showing(id, nullptr);
    }
    place_shown(now);
    m_effects.update(now);
    seat_drivers();
}

void VehicleShare::seat_drivers()
{
    std::set<core::PlayerId> seated;
    for (const core::NetId id : m_vehicles)
    {
        const core::PlayerId driver = m_seats.driver(id, m_locks ? m_locks->holder(id) : core::k_no_player);
        UObject* vehicle = m_entities->actor(id);
        if (driver == core::k_no_player || driver == m_local || !live_actor(vehicle) || !driver_seat(vehicle) ||
            seated.contains(driver))
        {
            continue;
        }
        m_puppets.seat(driver, vehicle);
        seated.insert(driver);
    }
    for (const core::PlayerId player : m_seated)
    {
        if (!seated.contains(player))
        {
            m_puppets.seat(player, nullptr);
        }
    }
    m_seated = std::move(seated);
}

core::PlayerId VehicleShare::driver_of(core::NetId id) const
{
    if (!m_running || !m_entities)
    {
        return core::k_no_player;
    }
    if (UObject* vehicle = m_entities->actor(id); live_actor(vehicle) && driven_here(vehicle))
    {
        return m_local;
    }
    return m_seats.driver(id, m_locks ? m_locks->holder(id) : core::k_no_player);
}

void VehicleShare::read_mine(double now)
{
    for (const core::NetId id : m_vehicles)
    {
        UObject* vehicle = m_entities->actor(id);
        if (!live_actor(vehicle))
        {
            continue;
        }
        const bool driving = driven_here(vehicle);
        core::DriveOwner& owner = m_mine[id];
        const core::PlayerId holder = m_locks ? m_locks->holder(id) : core::k_no_player;
        if (driving)
        {
            release(id);
            m_shown.erase(id);
            m_effects.taken(id);
        }
        else if (owner.active() && holder != core::k_no_player && holder != m_local)
        {
            owner.cancel();
        }
        // Parked and not streamed from here: reading it in full would only end in nothing to send.
        if (!driving && !owner.active() && !m_reset_pending)
        {
            continue;
        }
        const VehicleRead r = read_vehicle(vehicle);
        const std::uint8_t state = (r.full ? core::k_drive_full : 0) | (driving ? core::k_drive_seated : 0) |
                                   (r.pouring ? core::k_drive_pouring : 0) | (r.boost ? core::k_drive_boost : 0) |
                                   (r.crashed ? core::k_drive_crashed : 0);
        const float heat = r.glow;
        if (const int band = static_cast<int>(heat * 10.f); driving && band != m_heat_band[id])
        {
            m_heat_band[id] = band;
            log_info(k_system,
                     std::format("{} exhaust glow {:.2f} here (overheat {:.2f} of {:.2f}), sent to the others",
                                 name_of(vehicle), r.glow, r.overheat, r.overheat_limit));
        }
        const core::DriveSample sample{r.pos, r.rot, r.hold, r.target_hold, state, r.right, heat};
        if (m_reset_pending && !driving)
        {
            owner.moved(now, sample);
            m_shown.erase(id);
        }
        const core::DriveSend send = owner.sample(now, core::k_send_interval, driving, sample);
        if (send == core::DriveSend::None)
        {
            continue;
        }
        const bool last = send == core::DriveSend::Last;
        const std::uint8_t flags = state | (last ? 0 : core::k_drive_moving);
        m_outgoing.emplace_back(core::VehiclePoseMsg{core::k_no_player, id, ++m_seq, now, flags, r.pos, r.rot, r.hold,
                                                     r.target_hold, r.forward, r.right, r.fuel, r.overheat,
                                                     read_engine_rpm(vehicle), r.glow, read_wheels(vehicle)},
                                send != core::DriveSend::Stream);
        if (last)
        {
            log_info(k_system, std::format("{} stopped; sent where it stands", name_of(vehicle)));
        }
        else if (send == core::DriveSend::Seat && !driving)
        {
            log_info(k_system, std::format("got out of {}; told the other players", name_of(vehicle)));
        }
    }
    m_reset_pending = false;
}

void VehicleShare::tick(SyncContext& ctx)
{
    m_local = ctx.session.local_id();
    m_entities = &ctx.entities;
    const bool host = ctx.role == core::Role::Host;
    for (auto& [msg, reliable] : m_outgoing)
    {
        if (!m_running || m_local == core::k_no_player)
        {
            break;
        }
        msg.sender = m_local;
        const auto channel = reliable ? core::Channel::Reliable : core::Channel::Unreliable;
        if (host)
        {
            ctx.out.broadcast(msg, channel);
        }
        else
        {
            ctx.out.to_host(msg, channel);
        }
    }
    m_outgoing.clear();
}

void VehicleShare::on_pose(SyncContext& ctx, core::PlayerId from, const core::VehiclePoseMsg& msg)
{
    if (!m_running || !m_entities || from == ctx.session.local_id())
    {
        return;
    }
    const bool moving = (msg.flags & core::k_drive_moving) != 0;
    // A late pose from a player who lost the seat to someone else.
    const core::PlayerId holder = m_locks ? m_locks->holder(msg.vehicle) : core::k_no_player;
    if (moving && holder != core::k_no_player && holder != from)
    {
        return;
    }
    const core::NozzleVerdict verdict = m_drivers.receive(msg.vehicle, from, msg.seq, moving, ctx.now);
    if (verdict == core::NozzleVerdict::Ignored)
    {
        return;
    }
    const bool seated = (msg.flags & core::k_drive_seated) != 0;
    const bool seat_changed = m_seats.heard(msg.vehicle, from, seated);
    if (seat_changed && !seated)
    {
        log_info(k_system, std::format("player {} got out of vehicle {}", from, msg.vehicle));
    }
    switch (verdict)
    {
    case core::NozzleVerdict::Ignored:
        return;
    case core::NozzleVerdict::Moved:
        show(msg.vehicle, from, msg, ctx.now);
        break;
    case core::NozzleVerdict::Released:
        stop_showing(msg.vehicle, &msg);
        break;
    }
    if (ctx.role == core::Role::Host)
    {
        core::VehiclePoseMsg relay = msg;
        relay.sender = from;
        const bool reliable = !moving || seat_changed;
        ctx.out.broadcast_except(from, relay, reliable ? core::Channel::Reliable : core::Channel::Unreliable);
    }
}

void VehicleShare::show(core::NetId id, core::PlayerId from, const core::VehiclePoseMsg& msg, double now)
{
    UObject* vehicle = m_entities->actor(id);
    if (live_actor(vehicle) && driven_here(vehicle))
    {
        return; // the seat lock sorts out who keeps it
    }
    m_mine[id].cancel();
    Shown& shown = m_shown[id];
    if (shown.driver != from)
    {
        // A new driver has its own clock and sequence numbers.
        shown.driver = from;
        shown.motion = core::Interpolator{};
        shown.arm = core::Interpolator{};
        shown.last = core::VehiclePoseMsg{};
        log_info(k_system, std::format("player {} is driving {}", from, name_of(vehicle)));
    }
    shown.motion.push(core::PlayerTransform{from, msg.seq, msg.time, pose_of(msg)}, now);
    shown.arm.push(core::PlayerTransform{from, msg.seq, msg.time, arm_of(msg)}, now);
    const bool pour = (msg.flags & core::k_drive_pouring) != 0 && (shown.last.flags & core::k_drive_pouring) == 0;
    shown.last = msg;
    if (live_actor(vehicle))
    {
        hold(vehicle, id);
        write_vehicle(vehicle, msg);
        m_effects.heard(id, vehicle, msg, now);
        if (pour)
        {
            log_info(k_system, std::format("player {} empties the bucket of {}{}", from, name_of(vehicle),
                                           play_pour(vehicle) ? "" : "; could not play the pour here"));
        }
    }
}

void VehicleShare::stop_showing(core::NetId id, const core::VehiclePoseMsg* last)
{
    const auto it = m_shown.find(id);
    const core::VehiclePoseMsg* final_pose = last ? last : it != m_shown.end() ? &it->second.last : nullptr;
    UObject* vehicle = m_entities ? m_entities->actor(id) : nullptr;
    if (final_pose && live_actor(vehicle) && !driven_here(vehicle))
    {
        hold(vehicle, id);
        place_actor(vehicle, pose_of(*final_pose));
        write_arm(vehicle, final_pose->hold, final_pose->target_hold);
        write_vehicle(vehicle, *final_pose);
        log_info(k_system, std::format("{} stopped at the other player's spot", name_of(vehicle)));
    }
    m_effects.ended(id);
    if (it != m_shown.end())
    {
        m_shown.erase(it);
    }
}

void VehicleShare::place_shown(double now)
{
    for (auto it = m_shown.begin(); it != m_shown.end();)
    {
        UObject* vehicle = m_entities->actor(it->first);
        if (!live_actor(vehicle))
        {
            ++it;
            continue;
        }
        if (driven_here(vehicle))
        {
            it = m_shown.erase(it);
            continue;
        }
        hold(vehicle, it->first);
        if (const auto pose = it->second.motion.sample(now))
        {
            place_actor(vehicle, *pose);
        }
        if (const auto arm = it->second.arm.sample(now))
        {
            write_arm(vehicle, arm->pos.x, arm->pos.y);
        }
        if ((it->second.last.flags & core::k_drive_pouring) != 0)
        {
            follow_pour_sand(vehicle);
        }
        ++it;
    }
}

void VehicleShare::hold(UObject* vehicle, core::NetId id)
{
    const auto it = m_held.find(id);
    if (it != m_held.end() && it->second.Get() == vehicle)
    {
        return;
    }
    hold_still(vehicle);
    m_held[id] = FWeakObjectPtr(vehicle);
    log_info(k_system, std::format("{} follows the other player's game now (physics off here)", name_of(vehicle)));
}

void VehicleShare::release(core::NetId id)
{
    const auto it = m_held.find(id);
    if (it == m_held.end())
    {
        return;
    }
    if (UObject* vehicle = it->second.Get(); live_actor(vehicle))
    {
        let_drive(vehicle);
        log_info(k_system, std::format("{} is driven here; physics back on", name_of(vehicle)));
    }
    m_held.erase(it);
}

void VehicleShare::on_left(SyncContext&, core::PlayerId id)
{
    m_seats.drop_player(id);
    for (const core::NetId vehicle : m_drivers.drop_player(id))
    {
        stop_showing(vehicle, nullptr);
    }
}

void VehicleShare::dump_state(std::vector<std::string>& out, double) const
{
    std::set<core::NetId> mine;
    for (const auto& [id, owner] : m_mine)
    {
        if (owner.active())
        {
            mine.insert(id);
        }
    }
    std::set<core::NetId> shown;
    for (const auto& [id, s] : m_shown)
    {
        shown.insert(id);
    }
    std::set<core::NetId> held;
    for (const auto& [id, weak] : m_held)
    {
        held.insert(id);
    }
    out.push_back(std::format("vehicles: {} known, sending [{}], showing [{}], held still [{}]", m_vehicles.size(),
                              core::id_list(mine), core::id_list(shown), core::id_list(held)));
}

} // namespace gsscoop::game
