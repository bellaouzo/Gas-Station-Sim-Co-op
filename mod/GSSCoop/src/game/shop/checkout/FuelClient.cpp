#include "FuelClient.h"

#include "CashRegister.h"
#include "CheckoutLayout.h"
#include "core/DumpText.h"
#include "game/customers/CarControls.h"
#include "game/customers/CustomerShare.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/RawTypes.h"
#include "StationQueue.h"
#include "StationUse.h"

#include <format>
#include <string>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;
using namespace cash;

constexpr const char* k_fuel = "fuel";
const Prop<float> k_minigame_fuel{L"CurrentFuel"};     // FuelMiniGame_C
const ObjectProp k_minigame_customer{L"AICharacter"};  // FuelMiniGame_C
const Prop<float> k_tank_fuel{L"CurrentFuelCapacity"}; // a car's tank inventory
const Prop<float> k_tank_max{L"MaxFuelCapacity"};
const Prop<float> k_wanted_fuel{L"FuelAmount"}; // AAICharacterBase
const ObjectProp k_vehicle{L"Vehicle"};         // AAICharacterBase
constexpr const wchar_t* k_pump_class = STR("/Script/GSS2.FuelStation");
constexpr const char* k_pump_click =
    "/Game/Blueprints/Buildings/FuelStation/FuelStation_Bp.FuelStation_Bp_C:SimpleInteraction";
// The fuel cap only starts the minigame for a customer in the Wait state (EAIState 0). A replica has no
// AI controller, so the game reads another state for it.
constexpr const char* k_ai_state = "/Script/GSS2.AICharacterBase:GetAICharacterState";
constexpr std::uint8_t k_ai_wait = 0;
constexpr const char* k_cap_click =
    "/Game/Blueprints/Vehicles/VehicleParts/FuelEnters/FuelEnter_00.FuelEnter_00_C:SimpleInteraction";
// A replica's pump task must not move its car, run its queue or touch the notifications; the host's
// customer does all that.
constexpr const char* k_task_functions[] = {"StartTask",       "TickObject",         "CheckIfCanMoveLine",
                                            "MoveInQueue",     "QuitQueue",          "LeaveFuelStation",
                                            "FinishBeginTask", "StartWaitingInLine", "AddTakeFuelNotification",
                                            "UpdateCarPath",   "RemoveNotification"};

std::string name_of(UObject* obj)
{
    return obj ? narrow(obj->GetName()) : "none";
}

// The pump finds the fuel cap as a child actor of the customer's car, so list them all.
std::string child_actors(UObject* car)
{
    static UClass* cls = nullptr;
    if (!cls)
    {
        cls = find_object_as<UClass>(STR("/Script/Engine.ChildActorComponent"));
    }
    FunctionCall get(car, STR("K2_GetComponentsByClass"));
    if (!cls || !get.set<UObject*>("ComponentClass", cls) || !get.invoke())
    {
        return "unknown";
    }
    const RawArray found = get.get<RawArray>("ReturnValue").value_or(RawArray{});
    std::string out;
    for (std::int32_t i = 0; found.data && i < found.num; ++i)
    {
        UObject* component = reinterpret_cast<UObject* const*>(found.data)[i];
        UObject* child = field_object(component, STR("ChildActor"));
        out += std::format("{}{} = {}", i ? ", " : "", name_of(component),
                           child ? narrow(child->GetClassPrivate()->GetName()) : "none");
    }
    return out.empty() ? "none" : out;
}

// The fill's minigame is still up while its result is paid; it holds the litres pumped.
float spent_fuel(UObject* customer)
{
    std::vector<UObject*> widgets;
    find_all_of(STR("FuelMiniGame_C"), widgets);
    for (UObject* widget : widgets)
    {
        const auto* spent = k_minigame_fuel.ptr(widget);
        if (spent && k_minigame_customer.object(widget) == customer)
        {
            return core::plausible_litres(*spent) ? *spent : 0.f;
        }
    }
    return 0.f;
}

} // namespace

void FuelClient::install(HookRegistry& hooks)
{
    for (const char* function : k_task_functions)
    {
        hooks.block(std::string(k_fuel_task) + ":" + function, k_fuel,
                    [this](HookCall& call) { return is_replica_task(call); });
    }
    hooks.pre(k_pump_click, k_fuel, [this](HookCall& call) {
        UObject* pump = call.self();
        if (!m_running || !pump || !log_on(core::LogCat::Fuel))
        {
            return;
        }
        UObject* user = current_user(pump);
        log_verbose(k_fuel, std::format("pump {} clicked: current user {} (host customer {}) with car {}, queue [{}], "
                                        "nozzle held by {}",
                                        narrow(pump->GetName()), name_of(user), m_customers->replica_id(user),
                                        name_of(k_vehicle.object(user)), queue_text(pump), name_of(nozzle_user(pump))));
    });
    hooks.post(k_pump_click, k_fuel, [this](HookCall& call) {
        if (m_running && log_on(core::LogCat::Fuel))
        {
            log_verbose(k_fuel, std::format("pump click returned {}, nozzle held by {}",
                                            call.result<bool>().value_or(false), name_of(nozzle_user(call.self()))));
        }
    });
    hooks.post(k_ai_state, k_fuel, [this](HookCall& call) {
        if (staged_replica(call.self()))
        {
            call.set_return(k_ai_wait);
        }
    });
    hooks.pre(k_cap_click, k_fuel, [this](HookCall& call) {
        if (!m_in_session || !log_on(core::LogCat::Fuel))
        {
            return;
        }
        UObject* cap = call.self();
        FunctionCall vehicle(cap, STR("GetOwnerVehicle"));
        UObject* car = vehicle.invoke() ? vehicle.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
        UObject* owner = field_object(car, STR("Owner"));
        FunctionCall state(owner, STR("GetAICharacterState"));
        const int ai_state = state.invoke() ? state.get<std::uint8_t>("ReturnValue").value_or(255) : -1;
        UObject* task = k_current_task.object(owner);
        FunctionCall inventory(cap, STR("GetVehicleInventory"));
        UObject* tank = inventory.invoke() ? inventory.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
        const auto fuel = k_tank_fuel.get(tank);
        const auto max = k_tank_max.get(tank);
        const auto wanted = k_wanted_fuel.get(owner);
        log_verbose(k_fuel, std::format("fuel cap clicked: car {}, its owner {} (host customer {}), task {}, state {}, "
                                        "car fuel {:.1f} of {:.1f}, customer wants {:.1f}",
                                        name_of(car), name_of(owner), m_running ? m_customers->replica_id(owner) : 0,
                                        task ? class_name(task) : "none", ai_state, fuel.value_or(-1.f),
                                        max.value_or(-1.f), wanted.value_or(-1.f)));
    });
    hooks.post(k_cap_click, k_fuel, [this](HookCall& call) {
        if (m_in_session && log_on(core::LogCat::Fuel))
        {
            log_verbose(k_fuel, std::format("fuel cap click returned {}", call.result<bool>().value_or(false)));
        }
    });
}

void FuelClient::dump_state(std::vector<std::string>& out) const
{
    for (const auto& [pump, staged] : m_staged)
    {
        out.push_back(std::format("fuel: host customer {} staged at pump {}, replica {}, car {}", staged.customer, pump,
                                  staged.replica.Get() ? "alive" : "gone", staged.car.Get() ? "bound" : "not bound"));
    }
    out.push_back(std::format("fuel: {} staged at pumps, results sent for [{}], could not stage [{}]", m_staged.size(),
                              core::id_list(m_reported), core::id_list(m_failed)));
}

void FuelClient::start(EntityRegistry& entities, CustomerShare& customers)
{
    stop();
    m_entities = &entities;
    m_customers = &customers;
    m_running = true;
}

void FuelClient::stop()
{
    for (auto& [pump, s] : m_staged)
    {
        unstage(pump, s);
    }
    detach();
}

void FuelClient::detach()
{
    m_staged.clear();
    m_reported.clear();
    m_failed.clear();
    m_outgoing.clear();
    m_serve.clear();
    m_refresh.reset();
    m_refresh_now = false;
    m_running = false;
}

void FuelClient::tick(double now, core::Outbox& out)
{
    if (!m_running)
    {
        return;
    }
    for (const auto& msg : m_outgoing.take())
    {
        out.to_host(msg);
    }
    if (!m_customers->showing_replicas())
    {
        return;
    }
    // A task that just arrived is looked at now, without moving the regular check.
    if (std::exchange(m_refresh_now, false))
    {
        refresh();
    }
    else if (!m_refresh.waiting(now))
    {
        m_refresh.wait(now);
        refresh();
    }
    for (auto& [pump, s] : m_staged)
    {
        if (!m_reported.contains(s.customer)) // once fuelled it must not be served again
        {
            keep_at_head(pump, s);
        }
    }
    track_serving();
}

// Picking up the nozzle is when the game itself calls StartAssistant on the pump's customer, and putting
// it down is StopAssistant, so the host is told at the same moments.
void FuelClient::track_serving()
{
    std::map<core::NetId, core::NetId> serving;
    for (const auto& [pump, s] : m_staged)
    {
        if (s.replica.Get() && nozzle_user(m_entities->actor(pump)))
        {
            serving[s.customer] = pump;
        }
    }
    m_serve.update(serving, m_reported);
}

// Puts the host customer at each pump into that pump's queue here, and takes out one that moved on.
// Never in the middle of a fill: the nozzle has to be back first.
void FuelClient::refresh()
{
    const auto& tasks = m_customers->tasks();
    std::erase_if(m_reported, [&](core::NetId id) {
        const core::CustomerTaskMsg* task = tasks.find(id);
        return !task || task->task != k_fuel_task_name;
    });
    for (const auto& [pump, obj] : stations_of(*m_entities, k_pump_class))
    {
        const core::NetId wanted = wanted_at(pump);
        auto it = m_staged.find(pump);
        if ((it != m_staged.end() && it->second.customer == wanted) || nozzle_user(obj))
        {
            continue;
        }
        if (it != m_staged.end())
        {
            unstage(pump, it->second);
            m_staged.erase(it);
        }
        if (wanted != core::k_no_entity)
        {
            stage(pump, wanted);
        }
    }
}

// The first host customer whose pump task aims here: the one at the pump, the rest wait behind it.
core::NetId FuelClient::wanted_at(core::NetId pump) const
{
    const auto& tasks = m_customers->tasks();
    for (const core::NetId id : tasks.at(pump))
    {
        const core::CustomerTaskMsg* task = tasks.find(id);
        if (!task || task->task != k_fuel_task_name)
        {
            continue;
        }
        const bool usable = !m_reported.contains(id) && !m_failed.contains(id) && m_customers->replica(id);
        return usable ? id : core::k_no_entity;
    }
    return core::k_no_entity;
}

bool FuelClient::stage(core::NetId pump, core::NetId customer)
{
    UObject* station = m_entities->actor(pump);
    UObject* replica = m_customers->replica(customer);
    if (!station || !replica)
    {
        return false;
    }
    if (!give_station_task(m_classes, k_fuel_task, replica, station))
    {
        m_failed.insert(customer);
        log_warn(k_fuel, std::format("can't give customer {} a pump task; it can't be fuelled here", customer));
        return false;
    }
    const bool queued = call_with_actor(station, STR("AddToQueue"), "AICharacterBase", replica);
    Staged& staged = m_staged[pump] = Staged{customer, FWeakObjectPtr(replica)};
    UObject* car = bind_car(staged, replica);
    log_info(k_fuel, std::format("host customer {} is at pump {}{}; its car {}", customer, narrow(station->GetName()),
                                 queued ? "" : " (AddToQueue failed)", car ? narrow(car->GetName()) : "is not shown"));
    return true;
}

// The pump reaches the fuel cap through the customer's Vehicle, and the cap reaches the customer
// through the car's owner. A replica that never sat in its car here has no Vehicle, and a car the game
// removed is shown again as a new actor.
UObject* FuelClient::bind_car(Staged& staged, UObject* replica)
{
    UObject* car = m_customers->replica_car(staged.customer);
    if (!car)
    {
        return nullptr;
    }
    if (car != staged.car.Get())
    {
        staged.car = FWeakObjectPtr(car);
        prepare_car(car);
    }
    // The minigame's target: what the host's customer wants.
    const core::CustomerTaskMsg* task = m_customers->tasks().find(staged.customer);
    if (task && task->fuel > 0.f)
    {
        k_wanted_fuel.set(replica, task->fuel);
    }
    // A replica seated in its car here already has its Vehicle, but nothing ever owns a replica car.
    if (k_vehicle.object(replica) != car)
    {
        k_vehicle.set(replica, car);
    }
    if (field_object(car, STR("Owner")) != replica)
    {
        FunctionCall own(car, STR("SetOwner"));
        if (!own.set<UObject*>("NewOwner", replica) || !own.invoke())
        {
            log_warn(k_fuel, std::format("can't make host customer {} the owner of its car", staged.customer));
        }
    }
    return car;
}

// A car at a pump has its parts turned on once its driver gets out (VehicleInteractMode). A replica
// car is never driven, so this game never does that. Its fuel cap exists only if the host's car was
// set up for fuel when it spawned (CustomerSpawn.vehicle_setup).
void FuelClient::prepare_car(UObject* car)
{
    park_replica(car, true);
    UObject* cap = field_object(field_object(car, STR("FuelEnter")), STR("ChildActor"));
    if (!cap)
    {
        log_warn(k_fuel, std::format("car {} has no fuel cap, so its pump can't be used here; its parts: {}",
                                     narrow(car->GetName()), child_actors(car)));
    }
}

void FuelClient::unstage(core::NetId pump, Staged& staged)
{
    UObject* replica = staged.replica.Get();
    if (!replica)
    {
        return;
    }
    leave_station(m_entities->actor(pump), replica);
    log_info(k_fuel, std::format("host customer {} leaves this game's pump queue", staged.customer));
}

// The pick-up and the fill need the replica as the pump's current user (the first queue slot).
void FuelClient::keep_at_head(core::NetId pump, Staged& staged)
{
    UObject* station = m_entities->actor(pump);
    UObject* replica = m_customers->replica(staged.customer); // a respawned replica is a new actor
    if (!station || !replica)
    {
        return;
    }
    bind_car(staged, replica);
    if (queue_head(station) == replica && has_station_task(replica, station))
    {
        return;
    }
    if (!std::exchange(staged.logged_lost, true))
    {
        UObject* task = k_current_task.object(replica);
        log_warn(k_fuel,
                 std::format("pump {} lost host customer {}; queue [{}], replica {}, its task {}; putting it back",
                             narrow(station->GetName()), staged.customer, queue_text(station),
                             replica == staged.replica.Get() ? "unchanged" : "respawned",
                             task ? class_name(task) : "none"));
    }
    if (!has_station_task(replica, station))
    {
        give_station_task(m_classes, k_fuel_task, replica, station);
    }
    put_at_head(station, replica);
    staged.replica = FWeakObjectPtr(replica);
}

void FuelClient::on_task(const core::CustomerTaskMsg& task)
{
    if (!m_running)
    {
        return;
    }
    bool staged = task.task == k_fuel_task_name;
    for (const auto& [pump, s] : m_staged)
    {
        staged = staged || s.customer == task.id;
    }
    if (staged)
    {
        m_refresh_now = true;
    }
}

// The replica is destroyed next, so a fill in progress on it has to end first.
void FuelClient::on_customer_gone(core::NetId id)
{
    for (auto it = m_staged.begin(); it != m_staged.end();)
    {
        if (it->second.customer == id)
        {
            end_fill(it->first, id);
            unstage(it->first, it->second);
            it = m_staged.erase(it);
        }
        else
        {
            ++it;
        }
    }
    m_reported.erase(id);
    m_failed.erase(id);
}

void FuelClient::end_fill(core::NetId pump, core::NetId customer)
{
    UObject* station = m_entities->actor(pump);
    if (UObject* fill = running_fill(station))
    {
        const bool stopped = stop_fill(fill);
        log(stopped ? LogLevel::Info : LogLevel::Warning, k_fuel,
            std::format("host customer {} left during the fill here; {}", customer,
                        stopped ? "stopped it" : "could not stop it"));
    }
    else if (nozzle_user(station))
    {
        const bool back = put_back_nozzle(station);
        log(back ? LogLevel::Info : LogLevel::Warning, k_fuel,
            std::format("host customer {} left while the nozzle was out; {}", customer,
                        back ? "put it back" : "could not put it back"));
    }
}

bool FuelClient::staged_replica(UObject* actor) const
{
    // Asked on every AI state query in the game, so the common case leaves first.
    if (!m_running || m_staged.empty() || !actor)
    {
        return false;
    }
    for (const auto& [pump, s] : m_staged)
    {
        if (s.replica.Get() == actor && !m_reported.contains(s.customer))
        {
            return true;
        }
    }
    return false;
}

bool FuelClient::is_replica_task(HookCall& call) const
{
    return m_running && m_customers->replica_id(k_task_customer.object(call.self())) != core::k_no_entity;
}

// The fill ended here (FinishFuelMiniGame finishes the pump's customer). The host pays instead.
bool FuelClient::on_task_result(HookCall& call)
{
    if (!m_running)
    {
        return false;
    }
    const core::NetId id = m_customers->replica_id(call.self());
    if (id == core::k_no_entity)
    {
        return false;
    }
    if (ending_use())
    {
        return true; // ended by the mod; the host or the station's winner settles the customer
    }
    for (const auto& [pump, s] : m_staged)
    {
        if (s.customer == id && m_reported.insert(id).second)
        {
            core::CheckoutResultMsg msg{pump, id, call.get<std::uint8_t>("TaskResult").value_or(k_task_ignore),
                                        call.get<float>("money").value_or(0.f), spent_fuel(call.self())};
            if (msg.money < 0.f || msg.money > core::k_max_checkout_money)
            {
                msg.money = 0.f;
            }
            log_info(k_fuel, std::format("fuelled host customer {}: {}, {:.2f} L, {:.2f}; the host pays", id,
                                         result_text(msg.result), msg.spent_fuel, msg.money));
            m_outgoing.push(msg);
        }
    }
    return true;
}

} // namespace gsscoop::game
