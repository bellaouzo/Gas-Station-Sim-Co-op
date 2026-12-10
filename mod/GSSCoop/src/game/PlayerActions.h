#pragma once
// Actions a client asks the host to decide (core/session/Actions.h), for every system that has some.
#include "core/protocol/ActionMessages.h"
#include "core/session/Actions.h"
#include "SyncSystem.h"

#include <utility>

namespace gsscoop::game
{

class PlayerActions final : public SyncSystem
{
  public:
    void routes(SyncRouter& router) override;
    void tick(SyncContext& ctx) override;
    // Pending requests fail as TimedOut.
    void stop() override;

    // host: the handler for one action
    void handle(core::ActionId action, core::ActionHandler handler) { m_host.on(action, std::move(handler)); }
    // client: told of every accepted action of this kind, whoever asked
    void listen(core::ActionId action, core::ActionListener listener) { m_client.listen(action, std::move(listener)); }

    // done gets TimedOut right away unless this is a client in a session
    void request(SyncContext& ctx, core::ActionId action, core::NetId entity, core::Bytes args, core::ActionDone done);
    void request(const core::Session* session, core::Outbox& out, core::ActionId action, core::NetId entity,
                 core::Bytes args, core::ActionDone done, double now);

    core::ActionHost& host() { return m_host; }
    std::string dump() const override;
    void dump_state(std::vector<std::string>& out, double now) const override;

  private:
    core::ActionHost m_host;
    core::ActionClient m_client;
};

} // namespace gsscoop::game
