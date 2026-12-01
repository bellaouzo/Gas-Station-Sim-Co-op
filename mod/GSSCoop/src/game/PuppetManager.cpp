#include "PuppetManager.h"

#include "Log.h"

#include <Unreal/AActor.hpp>
#include <Unreal/FHitResult.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UFunction.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/World.hpp>

#include <format>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::AActor;
using RC::Unreal::FRotator;
using RC::Unreal::FVector;
using RC::Unreal::UClass;
using RC::Unreal::UFunction;
using RC::Unreal::UObject;

constexpr double k_spawn_retry = 2.0;

// Engine meshes that are usually cooked into shipping games; first one found wins.
constexpr const RC::CharType* k_mesh_candidates[] = {
    STR("/Engine/BasicShapes/Cube.Cube"),
    STR("/Engine/BasicShapes/Cylinder.Cylinder"),
    STR("/Engine/EngineMeshes/Sphere.Sphere"),
};

FVector to_fvector(const core::Vec3& v) { return FVector(v.x, v.y, v.z); }
FRotator to_frotator(const core::Rot3& r) { return FRotator(r.pitch, r.yaw, r.roll); }

// Call a UFunction by name with a caller-built POD param struct. Returns false if missing.
template <class Params> bool call(UObject* obj, const RC::CharType* function, Params& params)
{
    UFunction* fn = obj ? obj->GetFunctionByNameInChain(function) : nullptr;
    if (!fn)
    {
        return false;
    }
    obj->ProcessEvent(fn, &params);
    return true;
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
    if (auto* actor = static_cast<AActor*>(it->second.actor.Get()))
    {
        actor->K2_DestroyActor();
    }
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
        if (auto* actor = static_cast<AActor*>(p.actor.Get()))
        {
            actor->K2_DestroyActor();
        }
    }
    m_puppets.clear();
}

void PuppetManager::update(RC::Unreal::UWorld* world, double now)
{
    if (!world)
    {
        return;
    }
    for (auto& [id, p] : m_puppets)
    {
        const auto pose = p.interp.sample(now);
        if (!pose)
        {
            continue;  // no transform yet
        }
        auto* actor = static_cast<AActor*>(p.actor.Get());
        if (!actor)
        {
            if (now < p.next_spawn_attempt)
            {
                continue;
            }
            p.next_spawn_attempt = now + k_spawn_retry;
            actor = static_cast<AActor*>(spawn(world, *pose, p.name));
            p.actor = RC::Unreal::FWeakObjectPtr(actor);
            if (!actor)
            {
                continue;
            }
        }
        RC::Unreal::FHitResult hit{};
        actor->K2_SetActorLocationAndRotation(to_fvector(pose->pos), to_frotator(pose->rot), false, hit, true);
    }
}

bool PuppetManager::resolve_assets()
{
    if (m_assets_resolved)
    {
        return m_actor_class != nullptr;
    }
    m_assets_resolved = true;
    m_actor_class = RC::Unreal::UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr,
                                                                         STR("/Script/Engine.StaticMeshActor"));
    for (const auto* path : k_mesh_candidates)
    {
        m_mesh = RC::Unreal::UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, path);
        if (m_mesh)
        {
            break;
        }
    }
    if (!m_actor_class)
    {
        log_error("game", "StaticMeshActor class not found; puppets disabled");
    }
    if (!m_mesh)
    {
        log_warn("game", "no engine mesh found; puppets will be invisible");
    }
    return m_actor_class != nullptr;
}

UObject* PuppetManager::spawn(RC::Unreal::UWorld* world, const core::Pose& pose, const std::string& name)
{
    if (!resolve_assets())
    {
        return nullptr;
    }
    const FVector loc = to_fvector(pose.pos);
    const FRotator rot = to_frotator(pose.rot);
    AActor* actor = world->SpawnActor(static_cast<UClass*>(m_actor_class), &loc, &rot);
    if (!actor)
    {
        log_warn("game", std::format("could not spawn puppet for '{}'", name));
        return nullptr;
    }

    actor->SetActorEnableCollision(false);
    actor->SetActorScale3D(FVector(0.5, 0.5, 1.8));  // roughly person-sized cube, centred on the capsule

    auto** comp = actor->GetValuePtrByPropertyNameInChain<UObject*>(STR("StaticMeshComponent"));
    if (comp && *comp && m_mesh)
    {
        struct { std::uint8_t NewMobility; } mobility{2};  // EComponentMobility::Movable
        struct { UObject* NewMesh; bool ReturnValue; } mesh{m_mesh, false};
        call(*comp, STR("SetMobility"), mobility);
        call(*comp, STR("SetStaticMesh"), mesh);
    }
    log_info("game", std::format("spawned puppet for '{}'", name));
    return actor;
}

} // namespace gsscoop::game
