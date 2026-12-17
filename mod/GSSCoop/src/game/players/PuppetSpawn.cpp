// PuppetManager: spawning a puppet's character or cube, and removing the characters a loaded save still had.
#include "core/sync/PlayerStyles.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "PuppetLayout.h"
#include "PuppetManager.h"
#include "PuppetTint.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/World.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::AActor;
using RC::Unreal::FRotator;
using RC::Unreal::FVector;
using RC::Unreal::UClass;
using RC::Unreal::UObject;
using namespace puppet;

// Engine meshes that are usually cooked into shipping games; first one found wins.
constexpr const RC::CharType* k_cube_meshes[] = {
    STR("/Engine/BasicShapes/Cube.Cube"),
    STR("/Engine/BasicShapes/Cylinder.Cylinder"),
    STR("/Engine/EngineMeshes/Sphere.Sphere"),
};

} // namespace

void PuppetManager::sweep_leftovers(double now)
{
    const auto classes = m_looks.player_only_classes(m_spawner, now);
    if (classes.empty())
    {
        return; // AI manager not there yet, or every look is also an NPC's
    }
    m_sweep_due = false;
    std::size_t removed = 0;
    for (const auto& name : classes)
    {
        const auto wide = widen(name);
        std::vector<UObject*> found;
        find_all_of(wide, found);
        for (UObject* obj : found)
        {
            // FindAllOf also returns subclasses, and every NBM customer derives from the bare NBM bodies.
            if (!live_actor(obj) || is_puppet(obj) || obj->GetClassPrivate()->GetName() != wide)
            {
                continue;
            }
            // The game's own despawn ends its tasks and frees any queue spot; a car it had goes too.
            RC::Unreal::FWeakObjectPtr car(actor_field(obj, STR("Vehicle")));
            RC::Unreal::FWeakObjectPtr weak(obj);
            if (!FunctionCall(obj, STR("DestroySelf")).invoke())
            {
                destroy_actor(weak);
            }
            destroy_actor(car);
            ++removed;
        }
    }
    if (removed > 0)
    {
        log_info("game", std::format("removed {} player character(s) the loaded save still had", removed));
    }
}

UObject* PuppetManager::spawn(RC::Unreal::UWorld* world, core::PlayerId id, Puppet& p, const core::Pose& pose,
                              double now)
{
    if (p.look.empty())
    {
        p.look = pick_look(id, p, now);
        if (p.look.empty())
        {
            return nullptr; // the game's AI manager isn't there yet
        }
    }
    p.collision = PuppetCollision{};
    UObject* actor = spawn_character(world, p, pose);
    if (!actor)
    {
        actor = spawn_cube(world, pose);
        p.character = false;
        p.half_height = 0.f;
    }
    if (!actor)
    {
        log_warn("game", std::format("could not spawn puppet for '{}'", p.name));
        return nullptr;
    }
    p.actor = RC::Unreal::FWeakObjectPtr(actor);
    p.last_time = -1.0;
    p.sitting = false;
    p.seated = PuppetSeat{};
    p.seat_failed = RC::Unreal::FWeakObjectPtr();
    p.riding = Riding{};
    p.ride_failed = RC::Unreal::FWeakObjectPtr();
    p.tinted = false;
    log_info("game",
             std::format("spawned puppet for '{}' ({})", p.name, p.character ? short_class_name(p.look) : "cube"));
    return actor;
}

std::string PuppetManager::pick_look(core::PlayerId id, const Puppet& p, double now)
{
    if (std::string chosen = m_looks.chosen(p.body, m_spawner, now); !chosen.empty())
    {
        return chosen;
    }
    std::string look = m_looks.for_player(id, m_spawner, now);
    if (p.body != core::k_style_auto && !look.empty())
    {
        log_warn("game", std::format("player {} chose {}, which isn't loaded or is an NPC's here; showing {}", id,
                                     core::body_name(p.body), short_class_name(look)));
    }
    return look;
}

void PuppetManager::apply_tint(UObject* actor, core::PlayerId id, Puppet& p)
{
    p.tinted = true;
    if (!p.tint || !p.character)
    {
        return;
    }
    const std::size_t slots = tint_puppet(actor, p.look, *p.tint);
    if (slots == 0)
    {
        log_info("game", std::format("player {}'s character {} keeps its own colours", id, short_class_name(p.look)));
        return;
    }
    log_info("game", std::format("player {}'s top is now {:06X} ({} material slots)", id, *p.tint, slots));
}

UObject* PuppetManager::spawn_character(RC::Unreal::UWorld* world, Puppet& p, const core::Pose& pose)
{
    UObject* actor = m_spawner.spawn(world, p.look, pose);
    if (!actor)
    {
        return nullptr;
    }
    if (!p.collision.setup(actor))
    {
        log_warn("game", std::format("could not set up collision for '{}'; players walk through them", p.name));
    }
    else
    {
        log_info("game", std::format("'{}' blocks other players with {}", p.name,
                                     p.collision.on_mesh() ? "its body's shape" : "a capsule as wide as its body"));
    }
    // Without a controller the movement component would zero the velocity the animation reads.
    if (UObject* movement = field_object(actor, STR("CharacterMovement")))
    {
        set_component_tick(movement, false);
    }
    p.character = true;
    const auto capsule = pawn_capsule(actor);
    p.half_height = capsule ? capsule->half_height : 0.f;
    p.anim_base_speed = k_base_walk_speed.get(actor).value_or(0.f);
    p.speed = 0.f;
    p.running = false;
    p.walk_rate = -1.f;
    log_info("game", std::format("puppet walk cycle {:.0f} cm/s, player walks at {:.0f} cm/s", p.anim_base_speed,
                                 player_walk_speed()));
    return actor;
}

UObject* PuppetManager::spawn_cube(RC::Unreal::UWorld* world, const core::Pose& pose)
{
    if (!m_cube_resolved)
    {
        m_cube_resolved = true;
        m_cube_class = find_object_as<UClass>(STR("/Script/Engine.StaticMeshActor"));
        for (const auto* path : k_cube_meshes)
        {
            m_cube_mesh = find_object_as<UObject>(path);
            if (m_cube_mesh)
            {
                break;
            }
        }
        if (!m_cube_class || !m_cube_mesh)
        {
            log_error("game", "no puppet character and no engine mesh to fall back on; puppets disabled");
        }
    }
    if (!m_cube_class || !m_cube_mesh)
    {
        return nullptr;
    }
    const FVector loc(pose.pos.x, pose.pos.y, pose.pos.z);
    const FRotator rot(0.f, pose.rot.yaw, 0.f);
    AActor* actor = world->SpawnActor(static_cast<UClass*>(m_cube_class), &loc, &rot);
    if (!actor)
    {
        return nullptr;
    }
    actor->SetActorEnableCollision(false);
    actor->SetActorScale3D(FVector(0.5, 0.5, 1.8)); // roughly person-sized, centred on the capsule
    if (UObject* comp = field_object(actor, STR("StaticMeshComponent")))
    {
        FunctionCall mobility(comp, STR("SetMobility"));
        if (mobility.set<std::uint8_t>("NewMobility", 2)) // EComponentMobility::Movable
        {
            mobility.invoke();
        }
        FunctionCall mesh(comp, STR("SetStaticMesh"));
        if (mesh.set<UObject*>("NewMesh", m_cube_mesh))
        {
            mesh.invoke();
        }
    }
    return actor;
}

} // namespace gsscoop::game
