#include "LiftCustomer.h"

#include "game/customers/CustomerActors.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/maintenance/GarageParts.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <random>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr std::uint8_t k_repair_customer = 1; // ECustomerType
// The car spawns a frame or more after the call, then the driver's tree starts the drive.
constexpr double k_drive_wait = 20.0;
constexpr double k_park_wait = 15.0;
// A lift's road ends at its path point, beside the lift. A road that ends farther away isn't the lift's.
constexpr float k_road_end_near = 2500.f;
// After the move the car should stand at the road's end; farther means the move didn't happen.
constexpr float k_moved_near = 300.f;
constexpr std::uint8_t k_driving = 0;     // EDriveState::DRIVING
constexpr std::uint8_t k_world_space = 1; // ESplineCoordinateSpace::World
constexpr std::uint8_t k_unknown_state = 255;

// AAICharacterBase
const Prop<UObject*> k_current_task{L"CurrentActiveTask"};
const Prop<UObject*> k_target_actor{L"TargetActor"};
const Prop<UObject*> k_vehicle{L"Vehicle"};
// AGSSWheeledVehicle
const Prop<UObject*> k_spline{L"CurrentSpline"};
const Prop<UObject*> k_movement{L"NewVehicleMovementComponent"};
// UNewVehicleMovementComponent
const Prop<bool> k_new_mode{L"IsNewVehicleMovementEnabled"};
const Prop<std::uint8_t> k_drive_state{L"DriveState"};
// AGSSGameState
const ArrayLayout k_spawn_points{L"AISpawnPoint", sizeof(UObject*)};

std::vector<UObject*> customer_pawns()
{
    std::vector<UObject*> controllers;
    find_all_of(STR("AI_Human_C"), controllers);
    std::vector<UObject*> out;
    for (UObject* controller : controllers)
    {
        UObject* pawn = customer_of(controller);
        if (pawn && live_actor(pawn))
        {
            out.push_back(pawn);
        }
    }
    return out;
}

// No car on it, down, and no customer driving to it (their TargetActor is the lift from InitializeTask on).
bool lift_free(UObject* lift, const std::vector<UObject*>& pawns)
{
    if (lift_car(lift) || lift_up(lift).value_or(false))
    {
        return false;
    }
    return std::ranges::none_of(pawns, [lift](UObject* pawn) { return k_target_actor.object(pawn) == lift; });
}

float distance(const core::Vec3& a, const core::Vec3& b)
{
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

std::string name_of(UObject* obj)
{
    return obj ? narrow(obj->GetName()) : std::string("none");
}

UObject* random_spawn_point(UObject* game_state)
{
    const RawArray* list = k_spawn_points.array(game_state);
    std::vector<UObject*> live;
    for (std::int32_t i = 0; list && list->data && i < list->num && i < 256; ++i)
    {
        UObject* point = *reinterpret_cast<UObject**>(k_spawn_points.entry(*list, i));
        if (live_actor(point))
        {
            live.push_back(point);
        }
    }
    if (live.empty())
    {
        return nullptr;
    }
    static std::mt19937 rng{std::random_device{}()};
    return live[std::uniform_int_distribution<std::size_t>(0, live.size() - 1)(rng)];
}

struct RoadEnd
{
    core::Vec3 pos;
    core::Rot3 rot;
};

// The last point of the car's road (AGSSWheeledVehicle.CurrentSpline), once it has one.
std::optional<RoadEnd> road_end(UObject* car)
{
    UObject* spline = k_spline.object(car);
    if (!spline)
    {
        return std::nullopt;
    }
    FunctionCall count(spline, STR("GetNumberOfSplinePoints"));
    const std::int32_t points = count.invoke() ? count.get<std::int32_t>("ReturnValue").value_or(0) : 0;
    if (points < 2)
    {
        return std::nullopt;
    }
    FunctionCall at(spline, STR("GetLocationAtSplinePoint"));
    FunctionCall turn(spline, STR("GetRotationAtSplinePoint"));
    if (!at.set<std::int32_t>("PointIndex", points - 1) || !at.set<std::uint8_t>("CoordinateSpace", k_world_space) ||
        !at.invoke() || !turn.set<std::int32_t>("PointIndex", points - 1) ||
        !turn.set<std::uint8_t>("CoordinateSpace", k_world_space) || !turn.invoke())
    {
        return std::nullopt;
    }
    const auto pos = at.get<core::Vec3>("ReturnValue");
    const auto rot = turn.get<core::Rot3>("ReturnValue");
    if (!pos || !rot)
    {
        return std::nullopt;
    }
    return RoadEnd{*pos, *rot};
}

} // namespace

int LiftCustomer::free_lifts()
{
    const auto pawns = customer_pawns();
    const auto lifts = car_lifts();
    return static_cast<int>(std::ranges::count_if(lifts, [&](UObject* lift) { return lift_free(lift, pawns); }));
}

void LiftCustomer::forget()
{
    m_step = Step::Idle;
    m_before.clear();
    m_pawn.Reset();
    m_car.Reset();
    m_lift.Reset();
    m_waiting_logged = false;
}

ToolResult LiftCustomer::give_up(std::string text)
{
    forget();
    return failed(std::move(text));
}

ToolResult LiftCustomer::start(const ToolContext& ctx)
{
    if (m_step != Step::Idle)
    {
        return failed("still placing the last garage customer; wait for its line in the log");
    }
    if (car_lifts().empty())
    {
        return failed("no car lift here; is the workshop built?");
    }
    const int free = free_lifts();
    if (free == 0)
    {
        return failed("no free car lift: each one has a car on it, is up, or has a customer on the way");
    }
    UObject* ai = field_object(ctx.game_state, L"AIManager");
    UObject* point = random_spawn_point(ctx.game_state);
    if (!ai || !point)
    {
        return failed("no AIManager or spawn point");
    }
    forget();
    for (UObject* pawn : customer_pawns())
    {
        m_before.emplace_back(pawn);
    }
    FunctionCall call(ai, STR("TrySpawnVehicleForCustomerType"));
    if (!call.set<UObject*>("SpawnPoint", point) || !call.set<std::uint8_t>("CustomerType", k_repair_customer) ||
        !call.set<bool>("bIgnoreLimit", true) || !call.invoke())
    {
        forget();
        return failed("AIManager:TrySpawnVehicleForCustomerType failed");
    }
    m_step = Step::Spawned;
    m_deadline = ctx.now + k_drive_wait;
    return done(std::format("Spawned a garage customer at {}; its car goes onto a free lift ({} free) as soon as it "
                            "starts driving",
                            name_of(point), free));
}

std::optional<ToolResult> LiftCustomer::update(const ToolContext& ctx)
{
    switch (m_step)
    {
    case Step::Idle:
        return std::nullopt;
    case Step::Spawned:
        return find_customer(ctx);
    case Step::Moved:
        return check_parked(ctx);
    }
    return std::nullopt;
}

std::optional<ToolResult> LiftCustomer::find_customer(const ToolContext& ctx)
{
    if (!m_pawn.Get())
    {
        for (UObject* pawn : customer_pawns())
        {
            const bool known =
                std::ranges::any_of(m_before, [pawn](const FWeakObjectPtr& w) { return w.Get() == pawn; });
            UObject* task = k_current_task.object(pawn);
            if (!known && task && is_a(task, L"GoToCarRepair_C"))
            {
                m_pawn = pawn;
                break;
            }
        }
    }
    UObject* pawn = m_pawn.Get();
    if (!pawn)
    {
        if (ctx.now > m_deadline)
        {
            return give_up(std::format("no new garage customer showed up within {:.0f} s; either the spawn failed or "
                                       "the game found no free lift for it (GoToCarRepair_C:InitializeTask)",
                                       k_drive_wait));
        }
        return std::nullopt;
    }
    UObject* lift = k_target_actor.object(pawn);
    if (!lift || !is_a(lift, L"CarLift"))
    {
        return give_up(
            std::format("the new garage customer {} is heading to {}, not a car lift; it is left to the game",
                        name_of(pawn), name_of(lift)));
    }
    if (!m_lift.Get())
    {
        m_lift = lift;
        log_info("tools", std::format("garage customer {} picked {}; waiting for its car to start driving there",
                                      name_of(pawn), name_of(lift)));
    }
    return move_car(ctx);
}

std::optional<ToolResult> LiftCustomer::move_car(const ToolContext& ctx)
{
    UObject* pawn = m_pawn.Get();
    UObject* lift = m_lift.Get();
    UObject* car = k_vehicle.object(pawn);
    UObject* movement = car ? k_movement.object(car) : nullptr;
    const std::uint8_t state = movement ? k_drive_state.get(movement).value_or(k_unknown_state) : k_unknown_state;
    const auto end = car ? road_end(car) : std::nullopt;
    const float end_to_lift = end ? distance(end->pos, actor_location(lift)) : -1.f;
    const bool new_mode = movement && k_new_mode.get(movement).value_or(false);
    // TeleportToLocation only moves a car that is driving; otherwise it starts a retry timer of its own.
    const bool ready = end && end_to_lift <= k_road_end_near && (!new_mode || state == k_driving);
    if (!ready)
    {
        if (ctx.now > m_deadline)
        {
            return give_up(std::format("the garage customer's car {} never drove towards {} within {:.0f} s (road end "
                                       "{:.0f} cm from the lift, drive state {}); it is left to drive in",
                                       name_of(car), name_of(lift), k_drive_wait, end_to_lift, state));
        }
        if (end && end_to_lift > k_road_end_near && !std::exchange(m_waiting_logged, true))
        {
            log_info("tools", std::format("the road of car {} ends {:.0f} cm from {}; waiting for its road to the lift",
                                          name_of(car), end_to_lift, name_of(lift)));
        }
        return std::nullopt;
    }
    const core::Vec3 from = actor_location(car);
    bool called = false;
    if (new_mode)
    {
        FunctionCall teleport(movement, STR("TeleportToLocation"));
        called = teleport.set<core::Vec3>("TeleportLocation", end->pos) && teleport.invoke();
    }
    else
    {
        FunctionCall place(car, STR("K2_SetActorLocationAndRotation"));
        called = place.set<core::Vec3>("NewLocation", end->pos) && place.set<core::Rot3>("NewRotation", end->rot) &&
                 place.set<bool>("bTeleport", true) && place.invoke();
    }
    const float left = distance(actor_location(car), end->pos);
    if (!called || left > k_moved_near)
    {
        return give_up(std::format(
            "could not move car {} to the end of its road at {} ({}; {:.0f} cm from it); it is "
            "left to drive in",
            name_of(car), name_of(lift),
            new_mode ? "NewVehicleMovementComponent:TeleportToLocation" : "K2_SetActorLocationAndRotation", left));
    }
    m_car = car;
    m_step = Step::Moved;
    m_deadline = ctx.now + k_park_wait;
    log_info("tools", std::format("moved garage customer car {} {:.0f} m to the end of its road at {} ({}); waiting "
                                  "for the game to park it",
                                  name_of(car), distance(from, end->pos) / 100.f, name_of(lift),
                                  new_mode ? "TeleportToLocation" : "physics car, K2_SetActorLocationAndRotation"));
    return std::nullopt;
}

std::optional<ToolResult> LiftCustomer::check_parked(const ToolContext& ctx)
{
    UObject* car = m_car.Get();
    UObject* lift = m_lift.Get();
    if (!car || !lift)
    {
        return give_up("the garage customer's car or its lift went away before it parked");
    }
    if (lift_car(lift) == car)
    {
        const auto parts = car_parts(car);
        const auto present = std::ranges::count_if(parts, [](UObject* p) { return p != nullptr; });
        const std::size_t broken = broken_parts(car).size();
        std::string text = std::format("Garage customer's car {} is on {} with {} of {} parts broken; press a lift "
                                       "button to start the repair",
                                       name_of(car), name_of(lift), broken, present);
        forget();
        return done(std::move(text));
    }
    if (ctx.now > m_deadline)
    {
        UObject* task = k_current_task.object(m_pawn.Get());
        return give_up(
            std::format("car {} stands at the end of its road but isn't on {} after {:.0f} s ({:.0f} cm from "
                        "the lift, task {}); it is left to the game",
                        name_of(car), name_of(lift), k_park_wait, distance(actor_location(car), actor_location(lift)),
                        task ? narrow(task->GetClassPrivate()->GetName()) : std::string("none")));
    }
    return std::nullopt;
}

} // namespace gsscoop::game
