#include "CustomerHits.h"

#include "core/sync/CustomerHit.h"
#include "CustomerShare.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"

#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "customers";
constexpr const char* k_any_damage = "/Game/Blueprints/AICharacters/AIHumanBase_BP.AIHumanBase_BP_C:ReceiveAnyDamage";

} // namespace

void CustomerHits::install(HookRegistry& hooks)
{
    hooks.block(k_any_damage, k_system, [this](HookCall& call) { return on_damage(call); });
    m_actions.handle(core::k_action_hit_customer,
                     [this](core::PlayerId from, core::NetId customer, std::span<const std::uint8_t> args) {
                         const auto damage = core::decode_hit(args);
                         return damage ? on_remote(from, customer, *damage)
                                       : core::ActionReply{core::ActionStatus::BadArgs, {}, std::nullopt};
                     });
}

void CustomerHits::stop()
{
    SyncSystem::stop();
    m_outgoing.clear();
    m_last.clear();
}

void CustomerHits::tick(SyncContext& ctx)
{
    m_now = ctx.now;
    for (const Hit& hit : m_outgoing)
    {
        ++m_sent;
        m_actions.request(ctx, core::k_action_hit_customer, hit.customer, core::encode_hit(hit.damage),
                          [hit](const core::ActionOutcome& outcome) {
                              if (outcome.status != core::ActionStatus::Accepted)
                              {
                                  log_info(k_system,
                                           std::format("the host didn't take the hit on customer {} (status {})",
                                                       hit.customer, static_cast<int>(outcome.status)));
                              }
                          });
    }
    m_outgoing.clear();
}

bool CustomerHits::on_damage(HookCall& call)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return false;
    }
    const core::NetId id = m_customers.replica_id(call.self());
    if (id == core::k_no_entity)
    {
        return false; // not a copy of a host customer
    }
    const float damage = call.get<float>("Damage").value_or(0.f);
    auto& last = m_last[id];
    if (damage > 0.f && damage <= core::k_max_hit_damage && m_now - last >= core::k_hit_cooldown &&
        m_outgoing.size() < k_max_queued)
    {
        last = m_now;
        m_outgoing.push_back({id, damage});
        log_info(k_system, std::format("hit customer {} ({:.1f} damage); the host's customer reacts", id, damage));
    }
    return true;
}

core::ActionReply CustomerHits::on_remote(core::PlayerId from, core::NetId customer, float damage)
{
    UObject* pawn = m_customers.host_customer(customer);
    auto* statics =
        UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, STR("/Script/Engine.Default__GameplayStatics"));
    FunctionCall apply(statics, STR("ApplyDamage"));
    if (!pawn || !apply.set<UObject*>("DamagedActor", pawn) || !apply.set<float>("BaseDamage", damage) ||
        !apply.invoke())
    {
        log_info(k_system, std::format("player {} hit customer {}, which isn't here any more", from, customer));
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    ++m_applied;
    log_info(k_system, std::format("player {} hit customer {} ({:.1f} damage)", from, customer, damage));
    return {core::ActionStatus::Accepted, {}, std::nullopt};
}

std::string CustomerHits::dump() const
{
    if (m_sent == 0 && m_applied == 0)
    {
        return {};
    }
    return std::format("customer hits: {} sent to the host, {} applied from clients", m_sent, m_applied);
}

} // namespace gsscoop::game
