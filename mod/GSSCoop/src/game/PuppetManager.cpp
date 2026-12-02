#include "PuppetManager.h"

#include "CustomerAnimState.h"
#include "FunctionCall.h"
#include "Log.h"
#include "core/CustomerMessages.h"

#include <Unreal/AActor.hpp>
#include <Unreal/FHitResult.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UFunction.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/World.hpp>

#include <format>
#include <iterator>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::AActor;
using RC::Unreal::FRotator;
using RC::Unreal::FVector;
using RC::Unreal::UClass;
using RC::Unreal::UObject;

constexpr double k_spawn_retry = 2.0;

// Customers with the newer base mesh, the same kind the client's replicas already show.
// Picked by player id, so everyone sees a given player as the same person.
constexpr const char* k_character_classes[] = {
    "/Game/Blueprints/AICharacters/Customer_NBM_Ma_30.Customer_NBM_Ma_30_C",
    "/Game/Blueprints/AICharacters/Customer_NBM_FE_12.Customer_NBM_FE_12_C",
    "/Game/Blueprints/AICharacters/Customer_NBM_Ma_49.Customer_NBM_Ma_49_C",
    "/Game/Blueprints/AICharacters/Customer_NBM_FE_34.Customer_NBM_FE_34_C",
};

// Engine meshes that are usually cooked into shipping games; first one found wins.
constexpr const RC::CharType* k_cube_meshes[] = {
    STR("/Engine/BasicShapes/Cube.Cube"),
    STR("/Engine/BasicShapes/Cylinder.Cylinder"),
    STR("/Engine/EngineMeshes/Sphere.Sphere"),
};

const char* character_class(core::PlayerId id)
{
    const auto count = std::size(k_character_classes);
    return k_character_classes[(id + count - 1) % count];
}

float capsule_half_height(UObject* actor)
{
    FunctionCall get(field_object(actor, STR("CapsuleComponent")), STR("GetScaledCapsuleHalfHeight"));
    return get.invoke() ? get.get<float>("ReturnValue").value_or(0.f) : 0.f;
}

} // namespace

void PuppetManager::add(const core::PlayerInfo& player)
{
    auto& p = m_puppets[player.id];
    p.name = player.name;
    log_info("game", std::format("player {} '{}' joined", player.id, player.name));
}

void PuppetManager::remove(core::PlayerId id)
{
    const auto it = m_puppets.find(id);
    if (it == m_puppets.end())
    {
        return;
    }
    destroy_actor(it->second.actor);
    log_info("game", std::format("player {} '{}' left", id, it->second.name));
    m_puppets.erase(it);
}

void PuppetManager::push(const core::PlayerTransform& transform, double now)
{
    // A transform can arrive before PlayerJoined on a lossy start; create the entry anyway.
    m_puppets[transform.id].interp.push(transform, now);
}

void PuppetManager::clear()
{
    for (auto& [id, p] : m_puppets)
    {
        destroy_actor(p.actor);
    }
    m_puppets.clear();
}

void PuppetManager::update(RC::Unreal::UWorld* world, UObject* local_pawn, double now)
{
    if (!world)
    {
        return;
    }
    // Every player has the same pawn class, so the local capsule says how high a remote one's centre is.
    const float player_half = local_pawn ? capsule_half_height(local_pawn) : 0.f;
    for (auto& [id, p] : m_puppets)
    {
        auto pose = p.interp.sample(now);
        if (!pose)
        {
            continue;  // no transform yet
        }
        UObject* actor = p.actor.Get();
        if (!actor)
        {
            if (now < p.next_spawn_attempt)
            {
                continue;
            }
            p.next_spawn_attempt = now + k_spawn_retry;
            actor = spawn(world, id, p, *pose);
            if (!actor)
            {
                continue;
            }
        }
        pose->rot.pitch = 0.f;  // the pawn turns with yaw only; pitch is the camera
        pose->rot.roll = 0.f;
        if (p.character && player_half > 0.f && p.half_height > 0.f)
        {
            pose->pos.z += p.half_height - player_half;  // same feet height
        }
        place_actor(actor, *pose);
        if (p.character)
        {
            animate(actor, p, *pose, now);
        }
    }
}

UObject* PuppetManager::spawn(RC::Unreal::UWorld* world, core::PlayerId id, Puppet& p, const core::Pose& pose)
{
    UObject* actor = spawn_character(world, id, p, pose);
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
    log_info("game", std::format("spawned puppet for '{}' ({})", p.name,
                                 p.character ? short_class_name(character_class(id)) : "cube"));
    return actor;
}

UObject* PuppetManager::spawn_character(RC::Unreal::UWorld* world, core::PlayerId id, Puppet& p,
                                        const core::Pose& pose)
{
    UObject* actor = m_spawner.spawn(world, character_class(id), pose);
    if (!actor)
    {
        return nullptr;
    }
    // Players walk through it, and nothing in the world (trash, bins, traces) reacts to it.
    static_cast<AActor*>(actor)->SetActorEnableCollision(false);
    // Without a controller the movement component would zero the velocity the animation reads.
    if (UObject* movement = field_object(actor, STR("CharacterMovement")))
    {
        set_component_tick(movement, false);
    }
    p.character = true;
    p.half_height = capsule_half_height(actor);
    return actor;
}

void PuppetManager::animate(UObject* actor, Puppet& p, const core::Pose& pose, double now)
{
    write_anim_flags(actor, core::k_pose_anim_ground);
    write_movement_type(actor, 0);  // walking
    UObject* movement = field_object(actor, STR("CharacterMovement"));
    auto* velocity = movement ? movement->GetValuePtrByPropertyNameInChain<core::Vec3>(STR("Velocity")) : nullptr;
    if (velocity && p.last_time >= 0.0 && now > p.last_time)
    {
        const auto inv = static_cast<float>(1.0 / (now - p.last_time));
        *velocity = {(pose.pos.x - p.last_pos.x) * inv, (pose.pos.y - p.last_pos.y) * inv,
                     (pose.pos.z - p.last_pos.z) * inv};
    }
    p.last_pos = pose.pos;
    p.last_time = now;
}

UObject* PuppetManager::spawn_cube(RC::Unreal::UWorld* world, const core::Pose& pose)
{
    if (!m_cube_resolved)
    {
        m_cube_resolved = true;
        m_cube_class = RC::Unreal::UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr,
                                                                             STR("/Script/Engine.StaticMeshActor"));
        for (const auto* path : k_cube_meshes)
        {
            m_cube_mesh = RC::Unreal::UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, path);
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
    actor->SetActorScale3D(FVector(0.5, 0.5, 1.8));  // roughly person-sized, centred on the capsule
    if (UObject* comp = field_object(actor, STR("StaticMeshComponent")))
    {
        FunctionCall mobility(comp, STR("SetMobility"));
        if (mobility.set<std::uint8_t>("NewMobility", 2))  // EComponentMobility::Movable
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
