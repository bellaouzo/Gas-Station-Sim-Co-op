#pragma once
// Player actions the host decides: a client asks, the host's handler answers, and an accepted action
// may tell every client what changed. Pure logic; the game layer sends the messages.
#include "core/protocol/ActionMessages.h"

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace gsscoop::core
{

struct ActionReply
{
    ActionStatus status{ActionStatus::Accepted};
    Bytes data;                   // back to the requester
    std::optional<Bytes> applied; // set: broadcast ActionApplied with this data
};

using ActionHandler = std::function<ActionReply(PlayerId from, NetId entity, std::span<const std::uint8_t> args)>;

// Host side.
class ActionHost
{
  public:
    struct Outcome
    {
        ActionResultMsg result; // send to the requester
        std::optional<ActionAppliedMsg> applied;
    };

    void on(ActionId action, ActionHandler handler);
    // A handler that throws counts as Denied.
    Outcome handle(PlayerId from, const ActionRequestMsg& request);

  private:
    std::map<ActionId, ActionHandler> m_handlers;
};

struct ActionOutcome
{
    RequestId request{};
    ActionId action{};
    NetId entity{k_no_entity};
    ActionStatus status{ActionStatus::Accepted};
    Bytes data;
};

using ActionDone = std::function<void(const ActionOutcome&)>;
using ActionListener = std::function<void(const ActionAppliedMsg&)>;

// Client side.
class ActionClient
{
  public:
    // Returns the message to send. `done` runs once: with the host's result, or TimedOut.
    ActionRequestMsg request(ActionId action, NetId entity, Bytes args, double now, ActionDone done = {});
    // Late or unknown results are ignored and return false.
    bool on_result(const ActionResultMsg& result);
    // Fails every request older than timeout seconds with TimedOut; returns how many.
    std::size_t expire(double now, double timeout);
    // Drops every pending request as TimedOut (the session ended).
    void fail_all();

    void listen(ActionId action, ActionListener listener);
    void on_applied(const ActionAppliedMsg& applied) const;

    std::size_t pending() const { return m_pending.size(); }
    // One line per unanswered request, for the state dump.
    std::vector<std::string> describe(double now) const;

  private:
    struct Pending
    {
        ActionId action{};
        NetId entity{k_no_entity};
        double sent{};
        ActionDone done;
    };

    void finish(RequestId id, Pending& p, ActionStatus status, Bytes data);

    RequestId m_next{1};
    std::map<RequestId, Pending> m_pending;
    std::map<ActionId, std::vector<ActionListener>> m_listeners;
};

} // namespace gsscoop::core
