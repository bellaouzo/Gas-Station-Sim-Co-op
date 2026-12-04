#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/QuestSync.h"

#include <string>
#include <variant>
#include <vector>

using namespace gsscoop::core;

namespace
{

QuestLine line(const char* objective, int quest, int index, int progress = 0, int max = 0)
{
    return QuestLine{"/Game/Quests/Main.Main", "/Game/Quests/Q.Q", objective, quest, index, progress, max, true};
}

bool report_ok(const char* objective, int added, bool done)
{
    return QuestReportMsg{objective, added, done}.valid();
}

} // namespace

TEST(quest_broadcast_sends_changes_only)
{
    QuestBroadcast b;
    const std::vector<QuestLine> lines{line("A_C", 1, 0, 2, 5)};
    CHECK(b.changed(lines));
    CHECK(!b.changed(lines));
    CHECK(b.changed({line("A_C", 1, 0, 3, 5)}));
    CHECK(b.changed({}));
    CHECK(!b.changed({}));
    b.reset();
    CHECK(b.changed({}));
}

TEST(quest_plan_follows_the_host)
{
    const QuestLine host = line("B_C", 3, 1, 2, 5);
    CHECK(plan_line(host, nullptr) == QuestStep::Missing);
    QuestLine same = line("B_C", 3, 1, 2, 5);
    CHECK(plan_line(host, &same) == QuestStep::None);
    same.progress = 4;
    CHECK(plan_line(host, &same) == QuestStep::SetProgress);
    const QuestLine earlier_objective = line("A_C", 3, 0);
    CHECK(plan_line(host, &earlier_objective) == QuestStep::FinishLocal);
    const QuestLine earlier_quest = line("Z_C", 2, 4);
    CHECK(plan_line(host, &earlier_quest) == QuestStep::FinishLocal);
    const QuestLine later = line("C_C", 3, 2);
    CHECK(plan_line(host, &later) == QuestStep::Ahead);
    const QuestLine retro = line("R_C", -1, -1);
    CHECK(plan_line(host, &retro) == QuestStep::Unknown);
    const QuestLine between = line("", 3, -1);
    CHECK(plan_line(host, &between) == QuestStep::None);
}

TEST(quest_plan_leaves_uncounted_objectives_alone)
{
    const QuestLine host = line("Mail_C", 1, 0);
    QuestLine local = line("Mail_C", 1, 0);
    local.progress = 1;
    CHECK(plan_line(host, &local) == QuestStep::None);
}

TEST(quest_reports_count_on_the_current_objective_only)
{
    const std::vector<QuestLine> lines{line("Trash_C", 1, 1, 3, 5), line("Mail_C", 2, 0)};
    auto v = judge_report(QuestReportMsg{"Trash_C", 1, false}, lines);
    CHECK(v.kind == QuestVerdict::Kind::AddProgress);
    CHECK_EQ(v.added, 1);
    v = judge_report(QuestReportMsg{"Trash_C", 9, true}, lines);
    CHECK(v.kind == QuestVerdict::Kind::AddProgress);
    CHECK_EQ(v.added, 2);
    CHECK(judge_report(QuestReportMsg{"Trash_C", 0, true}, lines).kind == QuestVerdict::Kind::Ignore);
    CHECK(judge_report(QuestReportMsg{"Mail_C", 0, true}, lines).kind == QuestVerdict::Kind::Finish);
    CHECK(judge_report(QuestReportMsg{"Mail_C", 2, false}, lines).kind == QuestVerdict::Kind::Ignore);
    CHECK(judge_report(QuestReportMsg{"Old_C", 0, true}, lines).kind == QuestVerdict::Kind::Ignore);
    const std::vector<QuestLine> full{line("Trash_C", 1, 1, 5, 5)};
    CHECK(judge_report(QuestReportMsg{"Trash_C", 1, false}, full).kind == QuestVerdict::Kind::Ignore);
}

TEST(quest_progress_watch_reports_rises_once)
{
    QuestProgressWatch w;
    CHECK(!w.observe("Trash_C", 2).has_value());
    CHECK(!w.observe("Trash_C", 2).has_value());
    CHECK_EQ(w.observe("Trash_C", 4).value_or(0), 2);
    CHECK(w.awaiting("Trash_C"));
    CHECK(!w.observe("Trash_C", 4).has_value());
    w.host_state_arrived();
    CHECK(!w.awaiting("Trash_C"));
    w.set_known("Trash_C", 1);
    CHECK_EQ(w.observe("Trash_C", 2).value_or(0), 1);
    w.set_known("Trash_C", 5);
    CHECK(!w.observe("Trash_C", 5).has_value());
    CHECK(!w.observe("Trash_C", 3).has_value());
    w.reset();
    CHECK(!w.awaiting("Trash_C"));
    CHECK(!w.observe("Trash_C", 9).has_value());
}

TEST(quest_messages_reject_bad_values)
{
    CHECK(!report_ok("", 1, false));
    CHECK(!report_ok("A_C", 0, false));
    CHECK(!report_ok("A_C", -1, true));
    CHECK(!report_ok("A_C", k_max_quest_step + 1, false));
    CHECK(report_ok("A_C", 0, true));
    QuestLine bad = line("A_C", 1, 0, 2, 5);
    CHECK(bad.valid());
    bad.progress = -1;
    CHECK(!bad.valid());
    bad = line("A_C", -2, 0);
    CHECK(!bad.valid());
    bad = line("A_C", 1, 0);
    bad.line.clear();
    CHECK(!bad.valid());
    QuestStateMsg state{{line("A_C", 1, 0, 2, 5)}};
    state.lines[0].max = -3;
    CHECK(!decode(encode(Message{state})).has_value());
}

TEST(quest_state_round_trips)
{
    const QuestStateMsg sent{{line("A_C", 4, 2, 1, 3), line("B_C", -1, -1)}};
    const auto decoded = decode(encode(Message{sent}));
    CHECK(decoded.has_value());
    const auto* got = std::get_if<QuestStateMsg>(&*decoded);
    CHECK(got != nullptr);
    CHECK(got->lines == sent.lines);
}
