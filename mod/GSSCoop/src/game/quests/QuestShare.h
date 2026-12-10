#pragma once
#include "core/Every.h"
#include "core/protocol/QuestMessages.h"
#include "core/sync/QuestSync.h"
#include "game/SyncSystem.h"
#include "Quests.h"

#include <set>
#include <string>
#include <vector>

namespace gsscoop::game
{

class HookRegistry;

// One quest progress for the station, the host's (docs/systems/quests.md, "Implemented"). The host sends
// its quest lines; a client never finishes an objective by itself. It reports what its player did, and
// finishes objectives only to catch up with the host, with the paying actions taken out.
class QuestShare final : public SyncSystem
{
  public:
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host

  private:
    bool client_session() const { return m_running && m_role == core::Role::Client; }
    bool blocks_finish(RC::Unreal::UObject* objective);
    void drop_rewards(RC::Unreal::UObject* objective);

    void host_poll(SyncContext& ctx);
    void on_report(SyncContext& ctx, core::PlayerId from, const core::QuestReportMsg& report); // host

    void on_state(const core::QuestStateMsg& state); // client
    void client_poll(SyncContext& ctx);
    void report_progress(SyncContext& ctx, const std::vector<Quests::Live>& local);
    void follow(const core::QuestLine& host, const Quests::Live* local, double now);
    void note_once(const std::string& key, const std::string& message);

    Quests m_quests;
    core::Every m_poll{0.5};

    // host
    core::QuestBroadcast m_broadcast;

    // client
    std::vector<core::QuestLine> m_host_lines;
    bool m_have_host{};
    core::QuestProgressWatch m_watch;
    core::QuestCatchUp m_catch_up;
    std::vector<core::QuestReportMsg> m_reports;
    std::set<std::string> m_noted;
    bool m_applying{};
};

} // namespace gsscoop::game
