#pragma once
#include "core/Every.h"
#include "core/protocol/QuestMessages.h"
#include "core/sync/QuestSync.h"
#include "game/SyncSystem.h"
#include "Quests.h"
#include "TutorialObjectives.h"

#include <set>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <utility>
#include <vector>

namespace RC::Unreal
{
class UFunction;
} // namespace RC::Unreal

namespace gsscoop::game
{

class HookRegistry;

// One quest progress for the station, the host's (docs/systems/quests.md, "Implemented"). The host sends
// its quest lines; a client never finishes an objective by itself. It reports what its player did, and
// finishes objectives only to catch up with the host, with the paying actions taken out.
class QuestShare final : public SyncSystem
{
  public:
    // replay: the systems told before and after a catch-up finish, so its side effects stay here
    explicit QuestShare(std::vector<SyncSystem*> replay = {}) : m_replay(std::move(replay)) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host

  private:
    bool client_session() const { return m_running && m_role == core::Role::Client; }
    bool blocks_finish(RC::Unreal::UObject* objective);
    void on_finish(RC::Unreal::UObject* objective, RC::Unreal::UFunction* caller);
    void report_done(const std::string& path);
    void drop_rewards(RC::Unreal::UObject* objective);
    void host_stepped(RC::Unreal::UObject* objective, bool finished);

    void host_poll(SyncContext& ctx);
    void on_report(SyncContext& ctx, core::PlayerId from, const core::QuestReportMsg& report); // host

    void on_state(const core::QuestStateMsg& state); // client
    void client_poll(SyncContext& ctx);
    void report_progress(SyncContext& ctx, const std::vector<Quests::Live>& local);
    void follow(SyncContext& ctx, const core::QuestLine& host, const Quests::Live* local);
    void catch_up(SyncContext& ctx, const core::QuestLine& host, const Quests::Live& local);
    void note_once(const std::string& key, const std::string& message);

    std::vector<SyncSystem*> m_replay;
    Quests m_quests;
    TutorialObjectives m_tutorial;
    core::Every m_poll{0.5};
    double m_now{};

    // host
    core::QuestBroadcast m_broadcast;
    RC::Unreal::FWeakObjectPtr m_host_finished; // the objective whose finish last sent the lines early

    // client
    std::vector<core::QuestLine> m_host_lines;
    bool m_have_host{};
    core::QuestProgressWatch m_watch;
    core::QuestCatchUp m_catch_up;
    std::vector<core::QuestReportMsg> m_reports;
    std::set<std::string> m_noted;
    core::SequenceHold m_sequence;
    RC::Unreal::UObject* m_applying{}; // the objective a catch-up is finishing right now
    std::set<std::string> m_caught_up; // objectives finished by a catch-up, whose finish may end a frame later
};

} // namespace gsscoop::game
