#include "RepairWatch.h"

#include "core/sync/ToolHold.h"
#include "game/engine/ActorRead.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/items/ToolMeshes.h"
#include "game/players/PuppetManager.h"
#include "GarageParts.h"
#include "GarageShare.h"
#include "RepairReads.h"

#include <format>
#include <optional>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "garage";
constexpr auto k_cat = core::LogCat::Maintenance;

// The host shows the stream itself and passes it on to everyone but the player it came from.
template <class M> void relay(SyncContext& ctx, core::PlayerId from, M msg, core::Channel channel)
{
    if (ctx.role == core::Role::Host)
    {
        msg.sender = from;
        ctx.out.broadcast_except(from, msg, channel);
    }
}

std::string shape_text(const core::RepairShapeMsg& msg)
{
    return std::format("{} on car {} (part {}, {} meshes, {} car meshes hidden, {} scratches)",
                       core::repair_kind_text(msg.kind), msg.vehicle, msg.part, msg.meshes.size(), msg.hidden.size(),
                       msg.decals.size());
}

} // namespace

void RepairWatch::routes(SyncRouter& router)
{
    // On a client, the host relays every player's stream and names the player in it.
    router.on<core::RepairShapeMsg>([this](SyncContext& ctx, core::PlayerId from, const core::RepairShapeMsg& m) {
        on_shape(ctx, ctx.role == core::Role::Host ? from : m.sender, m);
    });
    router.on<core::RepairPosesMsg>([this](SyncContext& ctx, core::PlayerId from, const core::RepairPosesMsg& m) {
        on_poses(ctx, ctx.role == core::Role::Host ? from : m.sender, m);
    });
}

void RepairWatch::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = true;
}

void RepairWatch::stop()
{
    while (!m_shown.empty())
    {
        remove(m_shown.begin()->first);
    }
    for (const core::PlayerId id : m_facing)
    {
        m_puppets.face(id, std::nullopt);
    }
    m_facing.clear();
    m_view.clear();
    m_feed.clear();
    m_decal_slots.clear();
    m_read.reset();
    m_out_shapes.clear();
    m_out_poses.clear();
    m_skip_logged = false;
    m_sending = {core::k_no_entity, 0};
    m_running = false;
}

void RepairWatch::update(UWorld* world, UObject*, double now)
{
    if (!m_running)
    {
        return;
    }
    if (m_read.due(now))
    {
        read_mine(now);
    }
    for (const core::PlayerId id : m_view.expire(now))
    {
        log_info(k_system, std::format("nothing heard about player {}'s repair for a while; no longer shown", id));
        remove(id);
    }
    place(world, now);
}

void RepairWatch::read_mine(double now)
{
    std::optional<core::RepairReading> reading;
    const core::NetId vehicle = m_garage.repairing_car();
    if (vehicle != core::k_no_entity)
    {
        UObject* car = m_garage.repair_car(vehicle);
        const auto parts = car_parts(car);
        const std::uint8_t part = m_garage.repairing_part();
        UObject* fixing = part < parts.size() ? parts[part] : nullptr;
        // The minigame's actor outlives the fix by about 30 s with its meshes hidden; the repair ends with the fix.
        const bool broken = fixing && read_bool_property(fixing, L"bIsBroken").value_or(false);
        UObject* camera = broken ? repair::minigame_of(fixing) : nullptr;
        repair::ReadStats stats;
        reading = repair::read_minigame(camera, car, vehicle, part, stats);
        if (reading && reading->kind == core::k_garage_scratches)
        {
            reading->decals = repair::read_scratches(repair::car_pose(car), m_decal_slots, stats.skipped);
        }
        if (stats.skipped > 0 && !m_skip_logged)
        {
            m_skip_logged = true;
            log_warn(k_system,
                     std::format(
                         "{} piece(s) of this repair can't be shown to the others (too far from the car or too many)",
                         stats.skipped));
        }
    }
    if (!reading)
    {
        m_decal_slots.clear();
    }
    m_feed.read(reading, now);
    for (auto& msg : m_feed.take_shapes())
    {
        if (msg.active)
        {
            trace(k_cat, k_system, "sent repair: {}", shape_text(msg));
            if (msg.vehicle != m_sending.first || msg.part != m_sending.second)
            {
                log_info(k_system, std::format("sharing this repair of {} with the other players", shape_text(msg)));
                m_sending = {msg.vehicle, msg.part};
            }
        }
        else
        {
            log_info(k_system, std::format("the repair of part {} of car {} ended", msg.part, msg.vehicle));
            m_sending = {core::k_no_entity, 0};
            m_skip_logged = false;
        }
        m_out_shapes.push_back(std::move(msg));
    }
    if (auto poses = m_feed.take_poses())
    {
        trace(k_cat, k_system, "sent {} repair mesh pose(s)", poses->poses.size());
        m_out_poses.push_back(std::move(*poses));
    }
}

void RepairWatch::tick(SyncContext& ctx)
{
    const core::PlayerId local = ctx.session.local_id();
    if (m_running && local != core::k_no_player)
    {
        const bool host = ctx.role == core::Role::Host;
        const auto send = [&](auto msg, core::Channel channel) {
            msg.sender = local;
            if (host)
            {
                ctx.out.broadcast(msg, channel);
            }
            else
            {
                ctx.out.to_host(msg, channel);
            }
        };
        for (const auto& msg : m_out_shapes)
        {
            send(msg, core::Channel::Reliable);
        }
        for (const auto& msg : m_out_poses)
        {
            send(msg, core::Channel::Unreliable);
        }
    }
    m_out_shapes.clear();
    m_out_poses.clear();
}

void RepairWatch::on_shape(SyncContext& ctx, core::PlayerId from, const core::RepairShapeMsg& msg)
{
    if (!m_running || from == core::k_no_player || from == ctx.session.local_id())
    {
        return;
    }
    relay(ctx, from, msg, core::Channel::Reliable);
    const bool was = m_view.player(from) != nullptr;
    const bool changed = m_view.on_shape(from, msg, ctx.now);
    const bool is = m_view.player(from) != nullptr;
    if (was && !is)
    {
        log_info(k_system, std::format("player {} finished repairing part {} of car {}", from, msg.part, msg.vehicle));
        remove(from);
    }
    else if (is && changed)
    {
        if (!was)
        {
            log_info(k_system, std::format("player {} is repairing {}", from, shape_text(msg)));
        }
        trace(k_cat, k_system, "player {}'s repair: {}", from, shape_text(msg));
        rebuild(from);
    }
}

void RepairWatch::on_poses(SyncContext& ctx, core::PlayerId from, const core::RepairPosesMsg& msg)
{
    if (!m_running || from == core::k_no_player || from == ctx.session.local_id())
    {
        return;
    }
    relay(ctx, from, msg, core::Channel::Unreliable);
    const auto poses = m_view.on_poses(from, msg, ctx.now);
    auto shown = m_shown.find(from);
    if (shown == m_shown.end())
    {
        return;
    }
    for (const auto& pose : poses)
    {
        auto slot = shown->second.slots.find(pose.slot);
        if (slot != shown->second.slots.end())
        {
            const core::Pose at{pose.offset, pose.rot, {}};
            slot->second.motion.push(core::PlayerTransform{from, msg.seq, msg.time, at}, ctx.now);
        }
    }
}

void RepairWatch::on_left(SyncContext&, core::PlayerId id)
{
    m_view.drop(id);
    remove(id);
    if (m_facing.erase(id) > 0)
    {
        m_puppets.face(id, std::nullopt);
    }
}

void RepairWatch::dump_state(std::vector<std::string>& out, double) const
{
    const auto& sent = m_feed.sent();
    out.push_back(
        std::format("repair watch: sending {}; watching {} player(s)",
                    sent ? std::format("part {} of car {}, {} meshes", sent->part, sent->vehicle, sent->meshes.size())
                         : std::string{"nothing"},
                    m_view.players().size()));
    for (const auto& [id, watched] : m_view.players())
    {
        auto shown = m_shown.find(id);
        const std::size_t meshes = shown != m_shown.end() ? shown->second.slots.size() : 0;
        const std::size_t scratches = shown != m_shown.end() ? shown->second.decals.size() : 0;
        const std::size_t hidden = shown != m_shown.end() ? shown->second.hidden.size() : 0;
        out.push_back(std::format("repair watch: player {} repairing {} on car {} part {}: {} meshes, {} scratches, "
                                  "{} hidden here",
                                  id, core::repair_kind_text(watched.shape.kind), watched.shape.vehicle,
                                  watched.shape.part, meshes, scratches, hidden));
    }
}

} // namespace gsscoop::game
