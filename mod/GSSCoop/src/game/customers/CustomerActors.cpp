#include "CustomerActors.h"

#include "core/protocol/CustomerMessages.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"

#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FWeakObjectPtr.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

const Prop<std::uint8_t> k_setup{L"VehicleOptymalizeType"}; // AGSSWheeledVehicle

// Employees share the customers' Blueprint base and may share their controller.
bool is_employee(UObject* pawn)
{
    return is_a(pawn, STR("Employee_Base_C"));
}

} // namespace

Assistant assistant_of(UObject* task)
{
    UObject* assistant = task ? field_object(task, STR("Assistant")) : nullptr;
    if (!assistant)
    {
        return Assistant::None;
    }
    if (is_employee(assistant))
    {
        return Assistant::Employee;
    }
    return is_a(assistant, STR("GSSPlayerCharacter")) ? Assistant::LocalPlayer : Assistant::Other;
}

UObject* customer_of(UObject* controller)
{
    if (!controller || controller->IsUnreachable() || controller->HasAnyFlags(RF_ClassDefaultObject))
    {
        return nullptr;
    }
    UObject* pawn = actor_field(controller, STR("Pawn"));
    return pawn && !is_employee(pawn) ? pawn : nullptr;
}

int remove_local_customers()
{
    std::vector<UObject*> controllers;
    find_all_of(STR("AI_Human_C"), controllers);
    int removed = 0;
    for (UObject* controller : controllers)
    {
        UObject* pawn = customer_of(controller);
        if (!pawn)
        {
            continue;
        }
        const FWeakObjectPtr car(actor_field(pawn, STR("Vehicle")));
        FunctionCall(pawn, STR("DestroySelf")).invoke(); // the game's own despawn, which ends its tasks
        if (auto* left = static_cast<AActor*>(car.Get()))
        {
            left->K2_DestroyActor();
        }
        ++removed;
    }
    return removed;
}

std::uint8_t vehicle_setup(UObject* car)
{
    const auto setup = k_setup.get(car);
    return setup && *setup <= core::k_max_vehicle_setup ? *setup : 0;
}

} // namespace gsscoop::game
