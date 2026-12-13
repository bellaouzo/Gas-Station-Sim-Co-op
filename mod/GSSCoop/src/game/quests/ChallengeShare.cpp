#include "ChallengeShare.h"

#include "Challenges.h"
#include "core/ScopedSet.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "challenges";
constexpr auto k_cat = core::LogCat::Quests;
constexpr float k_held = 1'000'000.f; // a countdown that never runs out in a session

std::string text_of(const core::ChallengeStateMsg& m)
{
    return core::challenge_text(m.kind, m.parts, m.time_left);
}

} // namespace

void ChallengeShare::install(HookRegistry& hooks)
{
    // A client's stats count on the host (StatsShare); the host's counts come back with ChallengeState.
    hooks.block("/Script/GSS2.QuestChallengeManager:StatUpdated", k_system,
                [this](HookCall&) { return client_session() && !m_applying; });
}

void ChallengeShare::routes(SyncRouter& router)
{
    router.on<core::ChallengeStateMsg>([this](SyncContext& ctx, core::PlayerId, const core::ChallengeStateMsg& m) {
        if (!client_session())
        {
            return;
        }
        if (!m_host || m_host->serial != m.serial || m_host->kind != m.kind)
        {
            log_info(k_system, std::format("the host's challenge: {}", text_of(m)));
        }
        m_host = m;
        m_host_at = ctx.now;
        m_poll.reset();
    });
}

void ChallengeShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_layout_ok = challenge::check_layout(k_system);
}

void ChallengeShare::stop()
{
    if (m_held)
    {
        // The game's own countdown to its next challenge again.
        if (UObject* m = challenge::manager(m_singletons.cached(L"GSSGameState")))
        {
            challenge::reset_countdown(m);
        }
    }
    SyncSystem::stop();
    m_singletons.clear();
    m_poll.reset();
    m_broadcast.clear();
    m_host.reset();
    m_host_at = 0.0;
    m_started = 0;
    m_finish_logged = 0;
    m_applying = false;
    m_held = false;
}

void ChallengeShare::tick(SyncContext& ctx)
{
    if (!m_running || !m_layout_ok || !m_poll.due(ctx.now))
    {
        return;
    }
    UObject* game_state = m_singletons.find(L"GSSGameState", ctx.now);
    UObject* m = challenge::manager(game_state);
    if (!m)
    {
        return;
    }
    if (m_role == core::Role::Host)
    {
        host_poll(ctx, m);
    }
    else
    {
        client_poll(ctx, m, game_state);
    }
}

void ChallengeShare::host_poll(SyncContext& ctx, UObject* m)
{
    const auto reading = challenge::read(m);
    if (!reading)
    {
        return;
    }
    const auto before = m_broadcast.last();
    if (auto msg = m_broadcast.observe(*reading, ctx.now))
    {
        if (!before || before->serial != msg->serial || before->kind != msg->kind)
        {
            log_info(k_system, std::format("challenge here: {}", text_of(*msg)));
        }
        else
        {
            trace(k_cat, k_system, "challenge here: {}", text_of(*msg));
        }
        ctx.out.broadcast(*msg);
    }
}

void ChallengeShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (m_role == core::Role::Host && m_broadcast.last())
    {
        ctx.out.to_player(id, *m_broadcast.last());
    }
}

void ChallengeShare::client_poll(SyncContext& ctx, UObject* m, UObject* game_state)
{
    const auto local = challenge::read(m);
    if (!local)
    {
        return;
    }
    // This game must not roll a challenge of its own; the host's comes in ChallengeState.
    if (local->kind != core::ChallengeKind::PostGame && challenge::until_next(m) < k_held / 2)
    {
        challenge::set_until_next(m, k_held);
        if (!m_held)
        {
            log_info(k_system, "this game's own timed challenges are held off; the host's show here");
        }
        m_held = true;
    }
    if (!m_host)
    {
        return;
    }
    apply(core::plan_challenge(*local, *m_host, ctx.now - m_host_at, m_started), m, game_state);
}

void ChallengeShare::apply(const std::vector<core::ChallengeStep>& steps, UObject* m, UObject* game_state)
{
    core::ScopedSet applying(m_applying, true);
    bool started = false;
    for (const auto& step : steps)
    {
        switch (step.kind)
        {
        case core::ChallengeStep::Kind::Clear:
            challenge::clear(m);
            log_info(k_system, "dropped a challenge here that isn't the host's");
            break;
        case core::ChallengeStep::Kind::Start:
            if (!challenge::start(m, game_state, step.part))
            {
                log_warn(k_system, std::format("StartPostGameChallenge failed for stat {}", step.part.stat));
            }
            started = true;
            break;
        case core::ChallengeStep::Kind::Add:
            if (!challenge::add(m, step.part.stat, step.delta))
            {
                log_warn(k_system, std::format("StatUpdated failed for stat {}", step.part.stat));
            }
            trace(k_cat, k_system, "challenge stat {} {:+} to the host's {}", step.part.stat, step.delta,
                  step.part.active);
            break;
        case core::ChallengeStep::Kind::Timer:
            challenge::set_time_left(m, step.time);
            trace(k_cat, k_system, "challenge timer set to the host's {:.1f} s", step.time);
            break;
        case core::ChallengeStep::Kind::Finish:
            // The manager's own tick ends it on its next frame, with the host's counts.
            challenge::tick_on(m);
            challenge::set_time_left(m, 0.01f);
            if (m_finish_logged != m_started)
            {
                m_finish_logged = m_started;
                log_info(k_system, "the host's challenge ended; ending it here");
            }
            break;
        }
    }
    applying.restore();
    if (started)
    {
        m_started = m_host->serial;
        log_info(k_system, std::format("started the host's challenge here: {}", text_of(*m_host)));
    }
}

std::string ChallengeShare::dump() const
{
    if (m_role == core::Role::Host)
    {
        const auto& last = m_broadcast.last();
        return last ? std::format("challenges: sent {}", text_of(*last)) : std::string{};
    }
    return m_host ? std::format("challenges: the host's {} (serial {}, started here {})", text_of(*m_host),
                                m_host->serial, m_started)
                  : std::string{};
}

} // namespace gsscoop::game
