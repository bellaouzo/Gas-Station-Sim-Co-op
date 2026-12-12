#include "VipMarker.h"

#include "game/customers/CustomerShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "quests";

const Prop<UObject*> k_current_vip{L"CurrentVIP"}; // UVIPSubsystem

} // namespace

void VipMarker::reset()
{
    m_quests.reset();
    m_singletons.clear();
    m_log.reset();
}

core::NetId VipMarker::host_vip(double now)
{
    UObject* vip = k_current_vip.object(m_singletons.find(L"VIPSubsystem", now));
    return vip ? m_customers.customer_id(vip) : core::k_no_entity;
}

void VipMarker::follow(core::NetId vip, double now)
{
    UObject* replica = vip != core::k_no_entity ? m_customers.replica(vip) : nullptr;
    if (!replica)
    {
        return;
    }
    for (const Quests::Live& live : m_quests.read(now))
    {
        FunctionCall call(live.objective, STR("VIPSpawned"));
        if (!call.valid() || !m_log.due(handle_of(live.objective), vip))
        {
            continue;
        }
        if (call.set<UObject*>("VIPCustomer", replica) && call.invoke())
        {
            m_log.marked(handle_of(live.objective), vip);
            log_info(k_system, std::format("marked the host's VIP (customer {}) for {}", vip,
                                           short_name(class_path(live.objective))));
        }
    }
}

} // namespace gsscoop::game
