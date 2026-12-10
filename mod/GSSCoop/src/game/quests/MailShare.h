#pragma once
#include "core/Every.h"
#include "core/protocol/MailMessages.h"
#include "core/sync/MailSync.h"
#include "game/SyncSystem.h"
#include "Mail.h"

#include <string>
#include <vector>

namespace gsscoop::game
{

// Mail read on any machine is read on all of them (docs/systems/quests.md, "Implemented: mail read
// state"). Clients report what their player opened; the host keeps the station's set and sends it on.
class MailShare final : public SyncSystem
{
  public:
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host

  private:
    void on_opened(core::PlayerId from, const core::MailOpenedMsg& m); // host
    void on_read(const core::MailReadMsg& m);                          // client
    void poll(SyncContext& ctx);
    void host_learn(const std::vector<core::MailEntry>& local);
    void apply(const std::vector<core::MailEntry>& local, double now);

    core::MailSync m_sync;
    Mail m_mail;
    core::Every m_poll{0.5};
    bool m_send{};   // host: the set grew since it was last sent
    bool m_seeded{}; // host: mail read before the session is learned
    bool m_have_host{};
    bool m_red_dot_noted{};
};

} // namespace gsscoop::game
