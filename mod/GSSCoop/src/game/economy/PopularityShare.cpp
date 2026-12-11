#include "PopularityShare.h"

#include "game/engine/CachedObject.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::UObject;

constexpr const char* k_system = "economy";
constexpr const char* k_update_happy = "/Script/GSS2.GSSGameState:UpdateHappyAngry";
constexpr const char* k_hud_updated = "/Game/UI/Status_Widgets/Happy_Widget.Happy_Widget_C:OnHappyAngryUpdated";

} // namespace

void PopularityShare::install(HookRegistry& hooks)
{
    hooks.post(k_update_happy, k_system, [this](HookCall& call) { on_changed(call); });
    hooks.pre(k_hud_updated, k_system, [this](HookCall& call) { on_hud(call); });
    m_actions.handle(
        core::k_action_popularity, [this](core::PlayerId from, core::NetId, std::span<const std::uint8_t> args) {
            const auto change = core::decode_popularity(args);
            return change ? on_remote(from, *change) : core::ActionReply{core::ActionStatus::BadArgs, {}, std::nullopt};
        });
}

void PopularityShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
}

void PopularityShare::stop()
{
    SyncSystem::stop();
    m_outgoing.clear();
    m_shown.reset();
    m_level_up.reset();
}

void PopularityShare::tick(SyncContext& ctx)
{
    if (m_running && m_role == core::Role::Client)
    {
        m_level_up.tick(ctx.now);
    }
    for (const core::PopularityChange& change : m_outgoing)
    {
        ++m_sent;
        m_actions.request(ctx, core::k_action_popularity, core::k_no_entity, core::encode_popularity(change),
                          [change](const core::ActionOutcome& outcome) {
                              if (outcome.status != core::ActionStatus::Accepted)
                              {
                                  log_info(k_system, std::format("the host didn't take popularity {:+} (status {})",
                                                                 change.count, static_cast<int>(outcome.status)));
                              }
                          });
    }
    m_outgoing.clear();
}

void PopularityShare::on_changed(HookCall& call)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    // The mirror's redraw passes 0; anything else is this game's own change, which the mirror undoes.
    const std::int32_t count = call.get<std::int32_t>("Count").value_or(0);
    const std::uint8_t reason = call.get<std::uint8_t>("SourceOfRenown").value_or(0xFF);
    if (count == 0)
    {
        m_level_up.redrawn();
        return;
    }
    if (!core::client_caused(reason) || count > core::k_max_popularity_change || count < -core::k_max_popularity_change)
    {
        log_verbose(k_system, std::format("popularity {:+} (reason {}) here is the host's to decide", count, reason));
        return;
    }
    if (m_outgoing.size() < k_max_queued)
    {
        log_info(k_system, std::format("popularity {:+} (reason {}) here; the host applies it", count, reason));
        m_outgoing.push_back({count, reason});
    }
}

void PopularityShare::on_hud(HookCall& call)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    const core::PopularityReading now{call.get<std::int32_t>("CurrentPopularityLevel").value_or(0),
                                      call.get<std::int32_t>("HappyCount").value_or(0)};
    if (m_shown)
    {
        if (const auto rose = core::popularity_rose(*m_shown, now))
        {
            if (bool* happy = call.param<bool>("bIsHappy"))
            {
                *happy = *rose;
            }
        }
    }
    m_shown = now;
}

core::ActionReply PopularityShare::on_remote(core::PlayerId from, const core::PopularityChange& change)
{
    FunctionCall call(first_live_of(L"GSSGameState"), STR("UpdateHappyAngry"));
    const bool ok = call.set<std::int32_t>("Count", change.count) && call.set<UObject*>("Instaginator", nullptr) &&
                    call.set<std::uint8_t>("SourceOfRenown", change.reason) && call.invoke();
    if (!ok)
    {
        log_warn(k_system, std::format("could not apply player {}'s popularity {:+}", from, change.count));
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    ++m_applied;
    log_info(k_system,
             std::format("player {} changed popularity by {:+} (reason {})", from, change.count, change.reason));
    return {core::ActionStatus::Accepted, {}, std::nullopt};
}

std::string PopularityShare::dump() const
{
    if (m_sent == 0 && m_applied == 0 && m_level_up.played() == 0)
    {
        return {};
    }
    return std::format("popularity: {} changes sent to the host, {} applied from clients, {} level-ups played", m_sent,
                       m_applied, m_level_up.played());
}

} // namespace gsscoop::game
