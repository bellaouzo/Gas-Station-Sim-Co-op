#include "ClientAuthority.h"

#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"

#include <format>
#include <iterator>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_system = "suppress";

struct RuleDef
{
    std::string_view path;
    std::string_view what;
};

// A system's rules only belong here once the host replicates that system, otherwise the client just
// loses the feature. See docs/adr/0002-client-suppression.md.
constexpr RuleDef k_rules[] = {
    {"/Game/Blueprints/Managers/AIManager_BP.AIManager_BP_C:TrySpawnVehicle", "customer car spawn"},
    {"/Script/GSS2.AIManager:TrySpawnVehicleForCustomerType", "customer spawn by type"},
    {"/Script/GSS2.AIManager:TrySpawnNoCarCustomer", "walk-in customer spawn"},
    {"/Script/GSS2.AIManager:TrySpawnRvCustomer", "RV customer spawn"},
    {"/Script/GSS2.AIManager:SpawnVIPCustomer", "VIP customer spawn"},
    {"/Script/GSS2.AIManager:SpawnTaskCustomer", "task customer spawn"},
    {"/Script/GSS2.AIManager:SpawnPanickingCustomer", "panicking customer spawn"},
    // hour-tick work that rolls dice or changes shared state (docs/systems/time.md)
    {"/Script/GSS2.ShiftsManager:NextShiftStartsCheck", "employee shift check"},
    {"/Game/Blueprints/Events/Events/Event_NewEmployee.Event_NewEmployee_C:CustomEvent_0", "new employee offers"},
    // the offer list is the host's, mirrored through the field table
    {"/Game/Blueprints/Events/Events/Event_NewEmployee.Event_NewEmployee_C:RandomEmployees", "employee offer roll"},
    {"/Game/Blueprints/Events/Events/Event_Thief.Event_Thief_C:CustomEvent", "thief event"},
    // minute ticks of events that roll dice (docs/systems/rng.md); a tourist bus arrives as host customers
    {"/Game/Blueprints/Events/Events/Event_Bus.Event_Bus_C:OnGameTimeUpdated", "tourist bus event"},
    {"/Game/Blueprints/Events/Events/Event_Denis.Event_Denis_C:OnGameTimeUpdated", "graffiti event"},
    {"/Game/Blueprints/Events/Events/Event_Sandstorm.Event_Sandstorm_C:OnGameTimeUpdated", "sandstorm event"},
    // the host's sandstorm runs here too (EventShare), but its ruins come from the host's spawners
    {"/Game/VFX/Sandstorm/P_Sandstorm_BP.P_Sandstorm_BP_C:SelectSandPiles", "sandstorm ruin pick"},
    // Every AI car here is a replica of a host car: its trunk must not roll loot the host's car never had,
    // and an exit point must not destroy it before the host's CustomerGone.
    {"/Game/Blueprints/Vehicles/VehicleParts/BackMask/00_MaskBAck.00_MaskBack_C:RandomAwards", "trunk loot roll"},
    {"/Game/Blueprints/AI/"
     "ExitPoint_BP.ExitPoint_BP_C:BndEvt__StaticMesh_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__"
     "DelegateSignature",
     "exit point removing a car"},
    // The host's pump trash comes as litter; a client's own counter is also kept at 0 (CarWashShare).
    {"/Script/GSS2.CarWash:SpawnTrash", "car wash pump trash"},
};

} // namespace

void ClientAuthority::install(HookRegistry& hooks)
{
    m_rules.clear();
    m_rules.reserve(std::size(k_rules));
    for (const auto& def : k_rules)
    {
        m_rules.push_back(Rule{def.path, def.what});
    }
    // m_rules never grows after this, so the references captured below stay valid.
    for (Rule& rule : m_rules)
    {
        hooks.block(rule.path, k_system, [this, &rule](HookCall&) { return on_call(rule); });
    }
}

void ClientAuthority::set_active(bool active)
{
    if (active == m_active)
    {
        return;
    }
    m_active = active;
    for (Rule& rule : m_rules)
    {
        rule.blocked = 0;
    }
    log_info(k_system, active ? "client: host-only game logic is now skipped" : "host-only game logic runs again");
}

bool ClientAuthority::on_call(Rule& rule)
{
    if (!m_active)
    {
        return false;
    }
    if (rule.blocked++ == 0)
    {
        log_info(k_system, std::format("skipped {} ({}); later calls are skipped silently", rule.what, rule.path));
    }
    return true;
}

} // namespace gsscoop::game
