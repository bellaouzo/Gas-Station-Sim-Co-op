#include "ReplicaSpawn.h"

#include "FunctionCall.h"
#include "Log.h"
#include "RawTypes.h"

#include <cmath>
#include <cstdint>
#include <format>
#include <set>
#include <Unreal/AActor.hpp>
#include <Unreal/FHitResult.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "customers";
constexpr std::uint8_t k_always_spawn = 1; // ESpawnActorCollisionHandlingMethod::AlwaysSpawn
constexpr std::uint8_t k_no_auto_ai = 0;   // EAutoPossessAI::Disabled
constexpr double k_place_refresh = 0.5;    // seconds

// Loading is blocking, on the game thread, so a class that failed once isn't tried again.
std::set<std::string> g_failed;

// FTransform in UE 4.27: FQuat, then FVector translation and scale, each padded to 16 bytes.
struct alignas(16) RawTransform
{
    float rotation[4]{0.f, 0.f, 0.f, 1.f};
    float translation[3]{};
    float pad0{};
    float scale[3]{1.f, 1.f, 1.f};
    float pad1{};
};
static_assert(sizeof(RawTransform) == 48);

UObject* gameplay_statics()
{
    return UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, STR("/Script/Engine.Default__GameplayStatics"));
}

} // namespace

UObject* find_or_load_object(const std::string& path)
{
    const std::wstring wide = widen(path);
    if (auto* obj = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, wide.c_str()))
    {
        return obj;
    }
    UObject* kismet = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr,
                                                                 STR("/Script/Engine.Default__KismetSystemLibrary"));
    FunctionCall load(kismet, STR("LoadAsset_Blocking"));
    if (load.set<RawSoftPtr>("Asset", soft_ptr(wide)) && load.invoke())
    {
        return load.get<UObject*>("ReturnValue").value_or(nullptr);
    }
    return nullptr;
}

UObject* field_object(UObject* obj, const wchar_t* name)
{
    auto** p = obj ? obj->GetValuePtrByPropertyNameInChain<UObject*>(name) : nullptr;
    return p && *p && !(*p)->IsUnreachable() ? *p : nullptr;
}

void set_component_tick(UObject* component, bool enabled)
{
    FunctionCall tick(component, STR("SetComponentTickEnabled"));
    if (tick.set<bool>("bEnabled", enabled))
    {
        tick.invoke();
    }
}

void place_actor(UObject* actor, const core::Pose& pose)
{
    FHitResult hit{};
    static_cast<AActor*>(actor)->K2_SetActorLocationAndRotation(FVector(pose.pos.x, pose.pos.y, pose.pos.z),
                                                                FRotator(pose.rot.pitch, pose.rot.yaw, pose.rot.roll),
                                                                false, hit, true);
}

bool ActorPlacement::place(UObject* actor, const core::Pose& pose, double now)
{
    const bool same = m_placed && pose.pos.x == m_pose.pos.x && pose.pos.y == m_pose.pos.y &&
                      pose.pos.z == m_pose.pos.z && pose.rot.pitch == m_pose.rot.pitch &&
                      pose.rot.yaw == m_pose.rot.yaw && pose.rot.roll == m_pose.rot.roll;
    if (!same || now >= m_refresh_at)
    {
        place_actor(actor, pose);
        m_pose = pose;
        m_placed = true;
        m_refresh_at = now + k_place_refresh;
    }
    return !same;
}

float ActorPlacement::drift(UObject* actor) const
{
    if (!m_placed || !actor)
    {
        return 0.f;
    }
    const FVector l = static_cast<AActor*>(actor)->K2_GetActorLocation();
    const double dx = l.X() - m_pose.pos.x;
    const double dy = l.Y() - m_pose.pos.y;
    const double dz = l.Z() - m_pose.pos.z;
    return static_cast<float>(std::sqrt(dx * dx + dy * dy + dz * dz));
}

void ActorPlacement::put_back(UObject* actor) const
{
    if (m_placed && actor)
    {
        place_actor(actor, m_pose);
    }
}

void destroy_actor(FWeakObjectPtr& actor)
{
    if (auto* a = static_cast<AActor*>(actor.Get()))
    {
        a->K2_DestroyActor();
    }
    actor = FWeakObjectPtr();
}

std::string short_class_name(const std::string& path)
{
    const auto dot = path.rfind('.');
    return dot == std::string::npos ? path : path.substr(dot + 1);
}

UClass* ReplicaSpawner::load_class(const std::string& path)
{
    if (auto it = m_classes.find(path); it != m_classes.end())
    {
        if (UObject* cls = it->second.Get())
        {
            return static_cast<UClass*>(cls);
        }
    }
    if (g_failed.contains(path))
    {
        return nullptr;
    }
    const std::wstring wide = widen(path);
    auto* cls = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, wide.c_str());
    if (!cls)
    {
        // Not loaded on this machine yet (the host's AI loaded it asynchronously).
        UObject* kismet = UObjectGlobals::StaticFindObject<UObject*>(
            nullptr, nullptr, STR("/Script/Engine.Default__KismetSystemLibrary"));
        FunctionCall load(kismet, STR("LoadClassAsset_Blocking"));
        if (load.set<RawSoftPtr>("AssetClass", soft_ptr(wide)) && load.invoke())
        {
            cls = static_cast<UClass*>(load.get<UObject*>("ReturnValue").value_or(nullptr));
        }
    }
    if (!cls)
    {
        g_failed.insert(path);
        log_error(k_system, std::format("can't load {}; not trying again until the next map", path));
        return nullptr;
    }
    m_classes[path] = FWeakObjectPtr(cls);
    return cls;
}

void ReplicaSpawner::clear_failed()
{
    g_failed.clear();
}

UObject* ReplicaSpawner::spawn(UWorld* world, const std::string& class_path, const core::Pose& pose,
                               const std::function<void(UObject*)>& before_begin_play)
{
    UClass* cls = load_class(class_path);
    if (!cls)
    {
        return nullptr;
    }
    RawTransform xf;
    xf.translation[0] = pose.pos.x;
    xf.translation[1] = pose.pos.y;
    xf.translation[2] = pose.pos.z;

    UObject* statics = gameplay_statics();
    FunctionCall begin(statics, STR("BeginDeferredActorSpawnFromClass"));
    const bool args_ok = begin.set<UObject*>("WorldContextObject", world) && begin.set<UClass*>("ActorClass", cls) &&
                         begin.set<RawTransform>("SpawnTransform", xf) &&
                         begin.set<std::uint8_t>("CollisionHandlingOverride", k_always_spawn);
    UObject* actor = args_ok && begin.invoke() ? begin.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    if (!actor)
    {
        return nullptr;
    }
    // Before BeginPlay, so the game never gives the replica an AI controller.
    if (auto* auto_ai = actor->GetValuePtrByPropertyNameInChain<std::uint8_t>(STR("AutoPossessAI")))
    {
        *auto_ai = k_no_auto_ai;
    }
    if (before_begin_play)
    {
        before_begin_play(actor);
    }
    FunctionCall finish(statics, STR("FinishSpawningActor"));
    if (finish.set<UObject*>("Actor", actor) && finish.set<RawTransform>("SpawnTransform", xf))
    {
        finish.invoke();
    }
    place_actor(actor, pose);
    return actor;
}

} // namespace gsscoop::game
