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
    CHECK(plan_line(host, nullptr, false) == QuestStep::Missing);
    QuestLine same = line("B_C", 3, 1, 2, 5);
    CHECK(plan_line(host, &same, false) == QuestStep::None);
    same.progress = 4;
    CHECK(plan_line(host, &same, false) == QuestStep::SetProgress);
    const QuestLine earlier_objective = line("A_C", 3, 0);
    CHECK(plan_line(host, &earlier_objective, false) == QuestStep::FinishLocal);
    CHECK(plan_line(host, &earlier_objective, true) == QuestStep::FinishLocal);
    const QuestLine later_objective = line("C_C", 3, 2);
    CHECK(plan_line(host, &later_objective, false) == QuestStep::Ahead);
    const QuestLine between = line("", 3, -1);
    CHECK(plan_line(host, &between, false) == QuestStep::None);
}

TEST(quest_plan_orders_other_quests_by_what_this_game_finished)
{
    QuestLine host = line("FuelPriceBoard_C", 12, 0);
    host.quest = "/Game/Quests/FuelPriceBoard.FuelPriceBoard";
    QuestLine local = line("Q_46_O_01_BuyGarage_C", 46, 0);
    local.quest = "/Game/Quests/Q_46.Q_46";
    // The host's quest has the lower index but runs later; this game hasn't done it, so it is behind.
    CHECK(plan_line(host, &local, false) == QuestStep::FinishLocal);
    CHECK(plan_line(host, &local, true) == QuestStep::Ahead);
    const QuestLine retro = line("R_C", -1, -1);
    CHECK(plan_line(host, &retro, false) == QuestStep::FinishLocal);
    CHECK(plan_line(host, &retro, true) == QuestStep::Ahead);
    QuestLine unordered = line("X_C", 3, -1);
    unordered.quest = host.quest;
    CHECK(plan_line(host, &unordered, false) == QuestStep::FinishLocal);
}

TEST(quest_catch_up_is_bounded)
{
    QuestCatchUp c;
    CHECK(c.allow("Main", "H_C", "A_C"));
    CHECK(!c.allow("Main", "H_C", "A_C"));
    CHECK(c.allow("Main", "H_C", "B_C"));
    CHECK(c.allow("Other", "H_C", "A_C"));
    for (int i = 2; i < QuestCatchUp::k_max_steps; ++i)
    {
        CHECK(c.allow("Main", "H_C", "S" + std::to_string(i)));
    }
    CHECK(!c.allow("Main", "H_C", "Late_C"));
    CHECK(c.allow("Main", "H2_C", "Late_C"));
    c.reset();
    CHECK(c.allow("Main", "H2_C", "Late_C"));
}

TEST(quest_plan_leaves_uncounted_objectives_alone)
{
    const QuestLine host = line("Mail_C", 1, 0);
    QuestLine local = line("Mail_C", 1, 0);
    local.progress = 1;
    CHECK(plan_line(host, &local, false) == QuestStep::None);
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

TEST(quest_sequence_hold_waits_for_the_local_sequence)
{
    SequenceHold h;
    const SequenceHold::State playing{true, true, 10.1};
    CHECK(h.hold("Watch_C", playing, 100.0));
    CHECK(h.hold("Watch_C", playing, 110.0));
    CHECK(!h.hold("Watch_C", playing, 100.0 + 10.1 + SequenceHold::k_margin + 0.01));
    const SequenceHold::State over{true, false, 10.1};
    CHECK(!h.hold("Other_C", over, 5.0));
    const SequenceHold::State unknown{true, true, 0.0};
    CHECK(h.hold("Long_C", unknown, 0.0));
    CHECK(h.hold("Long_C", unknown, SequenceHold::k_unknown_length));
    CHECK(!h.hold("Long_C", unknown, SequenceHold::k_unknown_length + SequenceHold::k_margin));
}

TEST(quest_sequence_hold_gives_a_missing_player_a_moment)
{
    SequenceHold h;
    const SequenceHold::State none{false, false, 0.0};
    CHECK(h.hold("Watch_C", none, 1.0));
    CHECK(h.hold("Watch_C", none, 1.0 + SequenceHold::k_start_grace - 0.1));
    CHECK(!h.hold("Watch_C", none, 1.0 + SequenceHold::k_start_grace));
    // The wait is timed from the first ask, whatever the sequence does later.
    CHECK(!h.hold("Watch_C", SequenceHold::State{true, true, 1.0}, 1.0 + 1.0 + SequenceHold::k_margin));
    h.reset();
    CHECK(h.hold("Watch_C", none, 50.0));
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
