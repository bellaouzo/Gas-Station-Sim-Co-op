// The copies RepairWatch shows of another player's repair: the minigame's meshes and scratches at the
// car, and the car meshes hidden while it runs.
#include "core/sync/ToolHold.h"
#include "game/engine/ActorRead.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/items/ToolMeshes.h"
#include "game/players/PuppetManager.h"
#include "GarageShare.h"
#include "RepairReads.h"
#include "RepairWatch.h"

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

bool same_look(const core::ToolPart& a, const core::ToolPart& b)
{
    return a.mesh == b.mesh && a.skeletal == b.skeletal && a.anim == b.anim;
}

} // namespace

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

} // namespace gsscoop::game
