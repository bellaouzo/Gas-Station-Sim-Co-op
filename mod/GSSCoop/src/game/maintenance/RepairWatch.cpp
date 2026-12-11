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

bool same_look(const core::ToolPart& a, const core::ToolPart& b)
{
    return a.mesh == b.mesh && a.skeletal == b.skeletal && a.anim == b.anim;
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

void RepairWatch::rebuild(core::PlayerId id)
{
    const auto* watched = m_view.player(id);
    if (!watched)
    {
        return;
    }
    Shown& shown = m_shown[id];
    std::map<std::uint8_t, Slot> slots;
    for (const auto& mesh : watched->shape.meshes)
    {
        auto old = shown.slots.find(mesh.slot);
        if (old != shown.slots.end() && same_look(old->second.part, mesh.part))
        {
            Slot& slot = slots[mesh.slot] = std::move(old->second);
            shown.slots.erase(old);
            if (UObject* actor = slot.actor.Get(); live_actor(actor))
            {
                set_part_scale(actor, mesh.part.scale);
            }
            slot.part = mesh.part;
            continue;
        }
        slots[mesh.slot].part = mesh.part;
    }
    for (auto& [slot, gone] : shown.slots)
    {
        if (live_actor(gone.actor.Get()))
        {
            destroy_actor(gone.actor);
        }
    }
    shown.slots = std::move(slots);
    rebuild_decals(shown, watched->shape.decals);

    for (const auto& weak : shown.hidden)
    {
        repair::set_hidden_in_game(weak.Get(), false);
    }
    shown.hidden.clear();
    UObject* car = m_garage.repair_car(watched->shape.vehicle);
    for (const auto& part : watched->shape.hidden)
    {
        UObject* component = car ? repair::hidden_component(car, part) : nullptr;
        if (component && !repair::hidden_in_game(component))
        {
            repair::set_hidden_in_game(component, true);
            shown.hidden.emplace_back(component);
        }
    }
}

void RepairWatch::remove(core::PlayerId id)
{
    auto it = m_shown.find(id);
    if (it == m_shown.end())
    {
        return;
    }
    for (auto& [slot, copy] : it->second.slots)
    {
        if (live_actor(copy.actor.Get()))
        {
            destroy_actor(copy.actor);
        }
    }
    for (auto& [slot, copy] : it->second.decals)
    {
        if (live_actor(copy.actor.Get()))
        {
            destroy_actor(copy.actor);
        }
    }
    for (const auto& weak : it->second.hidden)
    {
        repair::set_hidden_in_game(weak.Get(), false);
    }
    m_shown.erase(it);
}

void RepairWatch::place(UWorld* world, double now)
{
    std::set<core::PlayerId> facing;
    for (auto& [id, shown] : m_shown)
    {
        const auto* watched = m_view.player(id);
        UObject* car = watched ? m_garage.repair_car(watched->shape.vehicle) : nullptr;
        if (!car || !live_actor(car))
        {
            continue;
        }
        const core::Pose frame = repair::car_pose(car);
        std::optional<core::Vec3> look;
        for (auto& [index, slot] : shown.slots)
        {
            const core::Pose moved = slot.motion.sample(now).value_or(core::Pose{slot.part.offset, slot.part.rot, {}});
            core::ToolPart at = slot.part;
            at.offset = moved.pos;
            at.rot = moved.rot;
            const core::Pose pose = core::part_pose(frame, at);
            UObject* actor = slot.actor.Get();
            if (!live_actor(actor))
            {
                if (slot.spawn_failed || !world)
                {
                    continue;
                }
                actor = spawn_part(world, slot.part);
                if (!actor)
                {
                    slot.spawn_failed = true;
                    log_warn(k_system, std::format("can't show {} of player {}'s repair", slot.part.mesh, id));
                    continue;
                }
                if (!animate_part(actor, slot.part))
                {
                    log_warn(k_system, std::format("{} of player {}'s repair shows without its animation {}",
                                                   slot.part.mesh, id, slot.part.anim));
                }
                set_part_scale(actor, slot.part.scale);
                slot.actor = FWeakObjectPtr(actor);
            }
            set_world_pose(actor, pose);
            look = look.value_or(pose.pos);
        }
        place_decals(world, id, shown, frame);
        m_puppets.face(id, look.value_or(actor_location(car)));
        facing.insert(id);
    }
    for (const core::PlayerId id : m_facing)
    {
        if (!facing.contains(id))
        {
            m_puppets.face(id, std::nullopt);
        }
    }
    m_facing = std::move(facing);
}

void RepairWatch::rebuild_decals(Shown& shown, const std::vector<core::RepairDecal>& decals)
{
    std::map<std::uint8_t, Decal> kept;
    for (const auto& decal : decals)
    {
        auto old = shown.decals.find(decal.slot);
        if (old != shown.decals.end() && old->second.decal.material == decal.material)
        {
            kept[decal.slot] = std::move(old->second);
            shown.decals.erase(old);
        }
        // A new size needs a new copy; DecalSize is only read when the decal is drawn again.
        Decal& copy = kept[decal.slot];
        const bool resized =
            copy.decal.size.x != decal.size.x || copy.decal.size.y != decal.size.y || copy.decal.size.z != decal.size.z;
        if (resized && live_actor(copy.actor.Get()))
        {
            destroy_actor(copy.actor);
            copy.opacity = -1.f;
        }
        copy.decal = decal;
    }
    for (auto& [slot, gone] : shown.decals)
    {
        if (live_actor(gone.actor.Get()))
        {
            destroy_actor(gone.actor);
        }
    }
    shown.decals = std::move(kept);
}

void RepairWatch::place_decals(UWorld* world, core::PlayerId id, Shown& shown, const core::Pose& frame)
{
    for (auto& [slot, copy] : shown.decals)
    {
        UObject* actor = copy.actor.Get();
        if (!live_actor(actor))
        {
            if (copy.spawn_failed || !world)
            {
                continue;
            }
            actor = repair::spawn_scratch(world, copy.decal);
            if (!actor)
            {
                copy.spawn_failed = true;
                log_warn(k_system, std::format("can't show scratch {} of player {}'s repair", copy.decal.material, id));
                continue;
            }
            copy.actor = FWeakObjectPtr(actor);
            copy.opacity = copy.decal.opacity;
            set_part_scale(actor, copy.decal.scale);
        }
        if (copy.opacity != copy.decal.opacity)
        {
            repair::set_scratch_opacity(actor, copy.decal.opacity);
            copy.opacity = copy.decal.opacity;
        }
        const core::ToolPart at{"decal", false, {}, copy.decal.offset, copy.decal.rot, copy.decal.scale};
        set_world_pose(actor, core::part_pose(frame, at));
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
