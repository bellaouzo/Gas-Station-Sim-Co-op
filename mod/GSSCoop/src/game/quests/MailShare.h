#pragma once
#include "core/Every.h"
#include "core/protocol/MailMessages.h"
#include "core/sync/MailListSync.h"
#include "core/sync/MailSync.h"
#include "game/SyncSystem.h"
#include "Mail.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::game
{

// Mail read on any machine is read on all of them, and mail the host has is added on the clients
// (docs/systems/quests.md, "Implemented: mail"). Clients report what their player opened; the host keeps
// the station's set and its mail list and sends them on.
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
    void on_list(const core::MailListMsg& m);                          // client
    void poll(SyncContext& ctx);
    void host_learn(const std::vector<core::MailEntry>& local);
    void host_send(SyncContext& ctx, const std::vector<core::MailEntry>& local);
    void apply(const std::vector<core::MailEntry>& local, double now);
    void add_missing(const std::vector<core::MailEntry>& local, double now); // client

    core::MailSync m_sync;
    core::MailListSync m_list;                    // host
    std::vector<core::MailListEntry> m_host_list; // client
    Mail m_mail;
    core::Every m_poll{0.5};
    std::optional<std::uint64_t> m_stamp; // Mail::stamp at the last poll
    bool m_changed{true};                 // the read set or the host's list changed since the last poll
    bool m_send{};                        // host: the set grew since it was last sent
    bool m_seeded{};                      // host: mail read before the session is learned
    bool m_have_host{};
    bool m_red_dot_noted{};
};

} // namespace gsscoop::game
