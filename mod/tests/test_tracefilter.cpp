#include "Check.h"

#include "TraceFilter.h"

using gsstracer::FilterSettings;
using gsstracer::split_list;
using gsstracer::TraceFilter;
using Verdict = TraceFilter::Verdict;

namespace
{
FilterSettings rate_only(int per_second)
{
    FilterSettings s;
    s.hot_calls_per_second = per_second;
    s.per_frame_streak = 0;
    return s;
}
} // namespace

TEST(tracefilter_split_list_trims_and_drops_empties)
{
    const auto items = split_list(" /Game/ ; /Script/GSS2. ;; ");
    CHECK_EQ(items.size(), std::size_t{2});
    CHECK_EQ(items[0], std::string("/Game/"));
    CHECK_EQ(items[1], std::string("/Script/GSS2."));
    CHECK(split_list("").empty());
}

TEST(tracefilter_include_prefix_and_exclude_substring)
{
    TraceFilter f(FilterSettings{});
    CHECK(f.matches("/Game/Blueprints/Customer_BP.Customer_BP_C:Pay"));
    CHECK(f.matches("/Script/GSS2.CashShop:AddMoney"));
    CHECK(!f.matches("/Script/Engine.Actor:K2_GetActorLocation"));
    CHECK(!f.matches("/Game/Blueprints/X.X_C:ExecuteUbergraph_X"));
    CHECK(!f.matches("/Game/Blueprints/X.X_C:ReceiveTick"));
}

TEST(tracefilter_empty_include_means_everything)
{
    FilterSettings s;
    s.include_prefixes.clear();
    s.exclude_substrings.clear();
    TraceFilter f(s);
    CHECK(f.matches("/Script/Engine.Actor:K2_GetActorLocation"));
}

TEST(tracefilter_hot_function_is_muted_once)
{
    TraceFilter f(rate_only(3));
    CHECK(f.on_call(1, 0.0, 0) == Verdict::Log);
    CHECK(f.on_call(1, 0.1, 10) == Verdict::Log);
    CHECK(f.on_call(1, 0.2, 20) == Verdict::Log);
    CHECK(f.on_call(1, 0.3, 30) == Verdict::BecameHot);
    CHECK(f.on_call(1, 5.0, 300) == Verdict::Skip);
    CHECK_EQ(f.muted_count(), std::size_t{1});
}

TEST(tracefilter_window_resets_after_one_second)
{
    TraceFilter f(rate_only(2));
    CHECK(f.on_call(7, 0.0, 0) == Verdict::Log);
    CHECK(f.on_call(7, 0.5, 30) == Verdict::Log);
    CHECK(f.on_call(7, 1.6, 100) == Verdict::Log);  // new window
    CHECK(f.on_call(7, 1.7, 110) == Verdict::Log);
}

TEST(tracefilter_consecutive_frames_mute_tick_like_functions)
{
    FilterSettings s;
    s.per_frame_streak = 3;
    TraceFilter f(s);
    CHECK(f.on_call(5, 0.000, 100) == Verdict::Log);
    CHECK(f.on_call(5, 0.016, 101) == Verdict::Log);
    CHECK(f.on_call(5, 0.033, 102) == Verdict::BecameHot);  // 3rd consecutive frame
    CHECK(f.on_call(5, 0.050, 103) == Verdict::Skip);
}

TEST(tracefilter_burst_within_one_frame_is_not_a_streak)
{
    FilterSettings s;
    s.per_frame_streak = 3;
    TraceFilter f(s);
    for (int i = 0; i < 18; ++i)
    {
        CHECK(f.on_call(9, 1.0, 500) == Verdict::Log);  // 18 markers spawned in one frame
    }
    CHECK(f.on_call(9, 2.0, 600) == Verdict::Log);  // gap resets the streak
}

TEST(tracefilter_baseline_mutes_everything_seen)
{
    TraceFilter f(FilterSettings{});
    f.set_baseline(true);
    CHECK(f.on_call(10, 0.0, 0) == Verdict::Skip);
    f.set_baseline(false);
    CHECK(f.on_call(10, 1.0, 60) == Verdict::Skip);  // seen during baseline
    CHECK(f.on_call(11, 1.0, 60) == Verdict::Log);   // new function
    f.clear_mutes();
    CHECK(f.on_call(10, 2.0, 120) == Verdict::Log);
    CHECK_EQ(f.muted_count(), std::size_t{0});
}

TEST(tracefilter_baseline_keeps_listed_functions)
{
    FilterSettings s;
    s.baseline_keep = {":TrySpawnVehicle", "TaskBase:StartTask"};
    TraceFilter f(s);
    CHECK(f.baseline_keeps("/Game/Blueprints/Managers/AIManager_BP.AIManager_BP_C:TrySpawnVehicle"));
    CHECK(f.baseline_keeps("/Script/GSS2.TaskBase:StartTask"));
    CHECK(!f.baseline_keeps("/Script/GSS2.TaskBase:FinishEndTask"));

    f.set_baseline(true);
    CHECK(f.on_call(20, 0.0, 0, true) == Verdict::Skip);  // nothing is logged during the baseline
    CHECK(f.on_call(21, 0.0, 0, false) == Verdict::Skip);
    f.set_baseline(false);
    CHECK(f.on_call(20, 1.0, 60, true) == Verdict::Log);
    CHECK(f.on_call(21, 1.0, 60, false) == Verdict::Skip);
    CHECK_EQ(f.muted_count(), std::size_t{1});
}

TEST(tracefilter_kept_functions_can_still_go_hot)
{
    FilterSettings s = rate_only(2);
    s.baseline_keep = {"Spawn"};
    TraceFilter f(s);
    CHECK(f.on_call(30, 0.0, 0, true) == Verdict::Log);
    CHECK(f.on_call(30, 0.1, 10, true) == Verdict::Log);
    CHECK(f.on_call(30, 0.2, 20, true) == Verdict::BecameHot);
}
