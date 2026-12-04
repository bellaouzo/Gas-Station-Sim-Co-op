#include "Actions.h"

#include <format>
#include <utility>

namespace gsscoop::core
{

void ActionHost::on(ActionId action, ActionHandler handler)
{
    m_handlers[action] = std::move(handler);
}

ActionHost::Outcome ActionHost::handle(PlayerId from, const ActionRequestMsg& request)
{
    Outcome out;
    out.result.request = request.request;
    const auto it = m_handlers.find(request.action);
    if (it == m_handlers.end() || !it->second)
    {
        out.result.status = ActionStatus::UnknownAction;
        return out;
    }
    ActionReply reply;
    try
    {
        reply = it->second(from, request.entity, request.args);
    }
    catch (...)
    {
        out.result.status = ActionStatus::Denied;
        return out;
    }
    out.result.status = reply.status;
    out.result.data = std::move(reply.data);
    if (reply.status == ActionStatus::Accepted && reply.applied)
    {
        out.applied = ActionAppliedMsg{request.action, request.entity, from, std::move(*reply.applied)};
    }
    return out;
}

ActionRequestMsg ActionClient::request(ActionId action, NetId entity, Bytes args, double now, ActionDone done)
{
    const RequestId id = m_next;
    m_next = m_next == 0xFFFFFFFFu ? 1 : m_next + 1; // 0 is never a valid id
    m_pending[id] = Pending{action, entity, now, std::move(done)};
    return ActionRequestMsg{id, action, entity, std::move(args)};
}

bool ActionClient::on_result(const ActionResultMsg& result)
{
    const auto it = m_pending.find(result.request);
    if (it == m_pending.end())
    {
        return false;
    }
    Pending p = std::move(it->second);
    m_pending.erase(it);
    finish(result.request, p, result.status, result.data);
    return true;
}

std::size_t ActionClient::expire(double now, double timeout)
{
    // Callbacks may start new requests, so take the expired ones out before calling any.
    std::vector<std::pair<RequestId, Pending>> expired;
    for (auto it = m_pending.begin(); it != m_pending.end();)
    {
        if (now - it->second.sent >= timeout)
        {
            expired.emplace_back(it->first, std::move(it->second));
            it = m_pending.erase(it);
        }
        else
        {
            ++it;
        }
    }
    for (auto& [id, p] : expired)
    {
        finish(id, p, ActionStatus::TimedOut, {});
    }
    return expired.size();
}

void ActionClient::fail_all()
{
    auto pending = std::exchange(m_pending, {});
    for (auto& [id, p] : pending)
    {
        finish(id, p, ActionStatus::TimedOut, {});
    }
}

void ActionClient::listen(ActionId action, ActionListener listener)
{
    m_listeners[action].push_back(std::move(listener));
}

void ActionClient::on_applied(const ActionAppliedMsg& applied) const
{
    const auto it = m_listeners.find(applied.action);
    if (it == m_listeners.end())
    {
        return;
    }
    for (const auto& listener : it->second)
    {
        listener(applied);
    }
}

void ActionClient::finish(RequestId id, Pending& p, ActionStatus status, Bytes data)
{
    if (p.done)
    {
        p.done(ActionOutcome{id, p.action, p.entity, status, std::move(data)});
    }
}

std::vector<std::string> ActionClient::describe(double now) const
{
    std::vector<std::string> out;
    for (const auto& [id, p] : m_pending)
    {
        out.push_back(std::format("action request {}: action {} on entity {}, unanswered for {:.1f} s", id, p.action,
                                  p.entity, now - p.sent));
    }
    return out;
}

} // namespace gsscoop::core
