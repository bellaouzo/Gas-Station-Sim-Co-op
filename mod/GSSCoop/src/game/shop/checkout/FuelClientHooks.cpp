// FuelClient's hooks: the pump task a replica must not run, the pump and fuel cap clicks, and a fill's result.
#include "CashRegister.h"
#include "CheckoutLayout.h"
#include "FuelClient.h"
#include "game/customers/CustomerShare.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "StationQueue.h"
#include "StationUse.h"

#include <format>
#include <string>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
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
