#include "CustomerMoods.h"

#include "CustomerShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"

#include <format>
#include <string_view>
#include <Unreal/Core/Containers/FString.hpp>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

const Prop<UObject*> k_customer_ref{L"AICharREF"}; // TestScalingWidget_C, the mood face

constexpr const char* k_system = "customers";
constexpr const char* k_update_happy = "/Game/UI/UI_Brushes/Employee/TestScalingWidget.TestScalingWidget_C:UpdateHappy";

std::string text_param(HookCall& call, std::string_view name)
{
    const FString* text = call.param<FString>(name);
    if (!text || text->Len() <= 0)
    {
        return {};
    }
    return narrow(std::wstring_view(**text, static_cast<std::size_t>(text->Len())));
}

} // namespace

void CustomerMoods::install(HookRegistry& hooks)
{
    hooks.post(k_update_happy, k_system, [this](HookCall& call) { on_update(call); });
}

void CustomerMoods::routes(SyncRouter& router)
{
    router.on<core::CustomerMoodMsg>([this](SyncContext&, core::PlayerId, const core::CustomerMoodMsg& m) {
        if (m_running && m_role == core::Role::Client)
        {
            show(m);
        }
    });
}

void CustomerMoods::stop()
{
    SyncSystem::stop();
    m_outgoing.clear();
}

void CustomerMoods::tick(SyncContext& ctx)
{
    for (const auto& mood : m_outgoing)
    {
        ctx.out.broadcast(mood);
    }
    m_outgoing.clear();
}

void CustomerMoods::on_update(HookCall& call)
{
    if (!m_running || m_role != core::Role::Host)
    {
        return;
    }
    // Every face hears every change; only the one whose customer caused it shows anything.
    UObject* customer = actor_field(call.self(), STR("AICharREF"));
    if (!customer || call.get<UObject*>("Instaginator").value_or(nullptr) != customer)
    {
        return;
    }
    const core::NetId id = m_customers.customer_id(customer);
    if (id == core::k_no_entity)
    {
        return;
    }
    core::CustomerMoodMsg mood{id,
                               call.get<std::int32_t>("HappyCount").value_or(0),
                               call.get<std::int32_t>("HappyMin").value_or(0),
                               call.get<std::int32_t>("HappyMax").value_or(0),
                               call.get<bool>("bIsHappy").value_or(false),
                               call.get<std::int32_t>("CurrentPopularityLevel").value_or(0),
                               text_param(call, "Reason")};
    if (mood.reason.size() > core::k_max_mood_reason)
    {
        mood.reason.clear();
    }
    log_verbose(k_system, std::format("customer {} is {} ({})", id, mood.happy ? "happy" : "angry", mood.reason));
    m_outgoing.push_back(std::move(mood));
}

void CustomerMoods::show(const core::CustomerMoodMsg& mood)
{
    UObject* replica = m_customers.replica(mood.id);
    if (!replica)
    {
        return;
    }
    FunctionCall get(field_object(replica, STR("Test3DWidget")), STR("GetUserWidgetObject"));
    UObject* widget = get.invoke() ? get.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    FunctionCall call(widget, STR("UpdateHappy"));
    if (!call.valid())
    {
        if (!m_logged_missing)
        {
            m_logged_missing = true;
            log_warn(k_system, std::format("customer {} has no mood widget here; its face isn't shown", mood.id));
        }
        return;
    }
    // The face compares the instigator with its own customer, so the replica stands in for the host's pawn.
    if (UObject** ref = k_customer_ref.ptr(widget); ref && !*ref)
    {
        *ref = replica;
    }
    call.set<std::int32_t>("HappyCount", mood.count);
    call.set<std::int32_t>("HappyMin", mood.min);
    call.set<std::int32_t>("HappyMax", mood.max);
    call.set<bool>("bIsHappy", mood.happy);
    call.set<std::int32_t>("CurrentPopularityLevel", mood.level);
    call.set<UObject*>("Instaginator", replica);
    call.set_string("Reason", widen(mood.reason));
    call.invoke();
}

} // namespace gsscoop::game
