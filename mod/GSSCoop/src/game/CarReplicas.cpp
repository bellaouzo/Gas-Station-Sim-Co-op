#include "CarReplicas.h"

#include "CarPaint.h"
#include "FunctionCall.h"
#include "Log.h"
#include "RawTypes.h"

#include <Unreal/AActor.hpp>
#include <Unreal/FHitResult.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/World.hpp>

#include <cstdint>
#include <format>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "customers";
constexpr double k_spawn_retry = 2.0;
constexpr std::uint8_t k_always_spawn = 1;  // ESpawnActorCollisionHandlingMethod::AlwaysSpawn
constexpr std::uint8_t k_no_auto_ai = 0;    // EAutoPossessAI::Disabled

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

UObject* object_field(UObject* obj, const TCHAR* name)
{
    auto** p = obj->GetValuePtrByPropertyNameInChain<UObject*>(name);
    return p ? *p : nullptr;
}

// The replica only follows the host: no physics, no driving logic of its own.
void make_inert(UObject* actor)
{
    if (UObject* root = object_field(actor, STR("RootComponent")))
    {
        FunctionCall physics(root, STR("SetSimulatePhysics"));
        if (physics.set<bool>("bSimulate", false))
        {
            physics.invoke();
        }
    }
    if (UObject* movement = object_field(actor, STR("VehicleMovement")))
    {
        FunctionCall(movement, STR("Deactivate")).invoke();
        FunctionCall tick(movement, STR("SetComponentTickEnabled"));
        if (tick.set<bool>("bEnabled", false))
        {
            tick.invoke();
        }
    }
}

void place(UObject* actor, const core::Pose& pose)
{
    FHitResult hit{};
    static_cast<AActor*>(actor)->K2_SetActorLocationAndRotation(
        FVector(pose.pos.x, pose.pos.y, pose.pos.z), FRotator(pose.rot.pitch, pose.rot.yaw, pose.rot.roll), false,
        hit, true);
}

std::string short_name(const std::string& path)
{
    const auto dot = path.rfind('.');
    return dot == std::string::npos ? path : path.substr(dot + 1);
}

} // namespace

void CarReplicas::add(const core::CustomerSpawnMsg& spawn)
{
    if (spawn.vehicle == core::k_no_entity || spawn.vehicle_class.empty() || m_cars.contains(spawn.vehicle))
    {
        return;  // a second passenger names a car we already have
    }
    Car& car = m_cars[spawn.vehicle];
    car.vehicle_class = spawn.vehicle_class;
    car.paint_colors = spawn.paint_colors;
    car.paint_scalars = spawn.paint_scalars;
    car.start.pos = spawn.vehicle_pos;
    car.start.rot = spawn.vehicle_rot;
}

void CarReplicas::remove(core::NetId id)
{
    const auto it = m_cars.find(id);
    if (it == m_cars.end())
    {
        return;
    }
    if (auto* actor = static_cast<AActor*>(it->second.actor.Get()))
    {
        actor->K2_DestroyActor();
    }
    m_cars.erase(it);
}

void CarReplicas::push(const core::AiTransformsMsg& msg, double now)
{
    for (const auto& p : msg.poses)
    {
        const auto it = m_cars.find(p.id);
        if (it != m_cars.end())
        {
            core::PlayerTransform t;
            t.seq = msg.seq;
            t.time = msg.time;
            t.pose.pos = p.pos;
            t.pose.rot = p.rot;
            it->second.interp.push(t, now);
        }
    }
}

void CarReplicas::update(UWorld* world, double now)
{
    if (!world)
    {
        return;
    }
    for (auto& [id, car] : m_cars)
    {
        const core::Pose pose = car.interp.sample(now).value_or(car.start);
        UObject* actor = car.actor.Get();
        if (!actor)
        {
            if (now < car.next_spawn)
            {
                continue;
            }
            car.next_spawn = now + k_spawn_retry;
            if (car.shown && !std::exchange(car.lost_logged, true))
            {
                log_warn(k_system, std::format("car {} was removed by this game; showing it again", id));
            }
            actor = spawn(world, id, car, pose);
            car.actor = FWeakObjectPtr(actor);
            if (!actor)
            {
                continue;
            }
            car.shown = true;
        }
        place(actor, pose);
    }
}

void CarReplicas::clear()
{
    for (auto& [id, car] : m_cars)
    {
        if (auto* actor = static_cast<AActor*>(car.actor.Get()))
        {
            actor->K2_DestroyActor();
        }
    }
    m_cars.clear();
}

UClass* CarReplicas::load_class(const std::string& path)
{
    if (auto it = m_classes.find(path); it != m_classes.end())
    {
        if (UObject* cls = it->second.Get())
        {
            return static_cast<UClass*>(cls);
        }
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
    if (cls)
    {
        m_classes[path] = FWeakObjectPtr(cls);
    }
    return cls;
}

UObject* CarReplicas::spawn(UWorld* world, core::NetId id, const Car& car, const core::Pose& pose)
{
    UClass* cls = load_class(car.vehicle_class);
    if (!cls)
    {
        if (m_failed_classes.insert(car.vehicle_class).second)
        {
            log_error(k_system, std::format("can't load car class {}; its replicas stay missing", car.vehicle_class));
        }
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
        log_warn(k_system, std::format("could not spawn car {} ({})", id, short_name(car.vehicle_class)));
        return nullptr;
    }
    // Before BeginPlay, so the game never gives the replica an AI driver.
    if (auto* auto_ai = actor->GetValuePtrByPropertyNameInChain<std::uint8_t>(STR("AutoPossessAI")))
    {
        *auto_ai = k_no_auto_ai;
    }
    FunctionCall finish(statics, STR("FinishSpawningActor"));
    if (finish.set<UObject*>("Actor", actor) && finish.set<RawTransform>("SpawnTransform", xf))
    {
        finish.invoke();
    }
    make_inert(actor);
    // BeginPlay already gave the replica its own random colour; paint it like the host's car.
    const std::size_t painted = apply_paint(actor, car.paint_colors, car.paint_scalars);
    log_info(k_system, std::format("car {} ({}) shown, {} of {} paint values applied", id,
                                   short_name(car.vehicle_class), painted,
                                   car.paint_colors.size() + car.paint_scalars.size()));
    return actor;
}

} // namespace gsscoop::game
