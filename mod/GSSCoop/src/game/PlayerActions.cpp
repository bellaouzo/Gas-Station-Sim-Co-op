#include "PlayerActions.h"

#include <format>
#include <utility>

namespace gsscoop::game
{
namespace
{

constexpr double k_action_timeout = 10.0;

} // namespace

void PlayerActions::routes(SyncRouter& router)
{
    router.on<core::ActionRequestMsg>([this](SyncContext& ctx, core::PlayerId from, const core::ActionRequestMsg& m) {
        auto out = m_host.handle(from, m);
        ctx.out.to_player(from, out.result);
        if (out.applied)
        {
            ctx.out.broadcast(*out.applied);
        }
    });
    router.on<core::ActionResultMsg>(
        [this](SyncContext&, core::PlayerId, const core::ActionResultMsg& m) { m_client.on_result(m); });
    router.on<core::ActionAppliedMsg>(
        [this](SyncContext&, core::PlayerId, const core::ActionAppliedMsg& m) { m_client.on_applied(m); });
}

void PlayerActions::tick(SyncContext& ctx)
{
    m_client.expire(ctx.now, k_action_timeout);
}

void PlayerActions::stop()
{
    m_running = false;
    m_client.fail_all();
}

std::string PlayerActions::dump() const
{
    return m_client.pending() ? std::format("{} action request(s) still unanswered", m_client.pending()) : "";
}

void PlayerActions::dump_state(std::vector<std::string>& out, double now) const
{
    for (auto& line : m_client.describe(now))
    {
        out.push_back(std::move(line));
    }
}

void PlayerActions::request(SyncContext& ctx, core::ActionId action, core::NetId entity, core::Bytes args,
                            core::ActionDone done)
{
    request(&ctx.session, ctx.out, action, entity, std::move(args), std::move(done), ctx.now);
}

void PlayerActions::request(const core::Session* session, core::Outbox& out, core::ActionId action, core::NetId entity,
                            core::Bytes args, core::ActionDone done, double now)
{
    if (!session || session->role() != core::Role::Client || !session->active())
    {
        if (done)
        {
            done(core::ActionOutcome{0, action, entity, core::ActionStatus::TimedOut, {}});
        }
        return;
    }
    out.to_host(m_client.request(action, entity, std::move(args), now, std::move(done)));
}

} // namespace gsscoop::game
