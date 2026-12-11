#include "Check.h"
#include "core/sync/ChallengeSync.h"

#include <vector>

using namespace gsscoop::core;

namespace
{

ChallengePart part(int stat, int needed, int active = 0)
{
    return ChallengePart{static_cast<std::uint8_t>(stat), needed, 300.f, active, 5};
}

ChallengeReading timed(std::vector<ChallengePart> parts, float time_left)
{
    return ChallengeReading{ChallengeKind::PostGame, std::move(parts), time_left};
}

ChallengeStateMsg host_timed(std::uint32_t serial, std::vector<ChallengePart> parts, float time_left)
{
    return ChallengeStateMsg{serial, ChallengeKind::PostGame, std::move(parts), time_left};
}

} // namespace

TEST(challenge_broadcast_numbers_each_challenge)
{
    ChallengeBroadcast b;
    auto m = b.observe(ChallengeReading{}, 0.0);
    CHECK(m && m->kind == ChallengeKind::None && m->serial == 0);
    CHECK(!b.observe(ChallengeReading{}, 1.0));

    m = b.observe(timed({part(5, 10)}, 200.f), 2.0);
    CHECK(m && m->serial == 1 && m->parts.size() == 1);
    CHECK(!b.observe(timed({part(5, 10)}, 199.f), 2.5));
    m = b.observe(timed({part(5, 10, 1)}, 199.f), 3.0);
    CHECK(m && m->serial == 1 && m->parts[0].active == 1);
    // the timer goes out again every few seconds
    CHECK(!b.observe(timed({part(5, 10, 1)}, 198.f), 4.0));
    m = b.observe(timed({part(5, 10, 1)}, 195.f), 6.5);
    CHECK(m && m->time_left == 195.f);

    m = b.observe(ChallengeReading{}, 7.0);
    CHECK(m && m->kind == ChallengeKind::None && m->parts.empty());
    m = b.observe(timed({part(5, 10)}, 200.f), 9.0);
    CHECK(m && m->serial == 2);
    CHECK(b.last() && b.last()->serial == 2);
}

TEST(challenge_plan_starts_the_hosts_challenge)
{
    const auto host = host_timed(3, {part(5, 10, 4)}, 100.f);
    const auto steps = plan_challenge(ChallengeReading{}, host, 1.0, 0);
    CHECK_EQ(steps.size(), std::size_t{3});
    CHECK(steps[0].kind == ChallengeStep::Kind::Start && steps[0].part.active == 0 && steps[0].part.stat == 5);
    CHECK(steps[1].kind == ChallengeStep::Kind::Add && steps[1].delta == 4);
    CHECK(steps[2].kind == ChallengeStep::Kind::Timer && steps[2].time == 99.f);

    // one this client already ran isn't started again
    CHECK(plan_challenge(ChallengeReading{}, host, 1.0, 3).empty());
}

TEST(challenge_plan_replaces_a_different_local_challenge)
{
    const auto host = host_timed(4, {part(5, 10)}, 100.f);
    const auto steps = plan_challenge(timed({part(7, 3, 1)}, 50.f), host, 0.0, 3);
    CHECK(!steps.empty());
    CHECK(steps[0].kind == ChallengeStep::Kind::Clear);
    CHECK(steps[1].kind == ChallengeStep::Kind::Start);
}

TEST(challenge_plan_follows_counts_and_timer)
{
    const auto host = host_timed(3, {part(5, 10, 6)}, 80.f);
    auto steps = plan_challenge(timed({part(5, 10, 4)}, 80.2f), host, 0.0, 3);
    CHECK_EQ(steps.size(), std::size_t{1});
    CHECK(steps[0].kind == ChallengeStep::Kind::Add && steps[0].delta == 2);

    steps = plan_challenge(timed({part(5, 10, 6)}, 70.f), host, 0.0, 3);
    CHECK_EQ(steps.size(), std::size_t{1});
    CHECK(steps[0].kind == ChallengeStep::Kind::Timer && steps[0].time == 80.f);

    // the timer never runs out here before the host's
    steps = plan_challenge(timed({part(5, 10, 6)}, 2.f), host_timed(3, {part(5, 10, 6)}, 1.f), 5.0, 3);
    CHECK_EQ(steps.size(), std::size_t{1});
    CHECK(steps[0].time == k_challenge_timer_floor);

    CHECK(plan_challenge(timed({part(5, 10, 6)}, 80.f), host, 0.0, 3).empty());
}

TEST(challenge_plan_ends_with_the_host)
{
    const ChallengeStateMsg none{3, ChallengeKind::None, {}, 0.f};
    auto steps = plan_challenge(timed({part(5, 10, 6)}, 30.f), none, 0.0, 3);
    CHECK_EQ(steps.size(), std::size_t{1});
    CHECK(steps[0].kind == ChallengeStep::Kind::Finish);
    CHECK(plan_challenge(ChallengeReading{}, none, 0.0, 3).empty());
}

TEST(challenge_plan_counts_quest_challenges_only)
{
    const ChallengeStateMsg host{0, ChallengeKind::Objective, {part(2, 5, 3)}, 0.f};
    auto steps = plan_challenge(ChallengeReading{ChallengeKind::Objective, {part(2, 5, 1)}, 0.f}, host, 0.0, 0);
    CHECK_EQ(steps.size(), std::size_t{1});
    CHECK(steps[0].kind == ChallengeStep::Kind::Add && steps[0].delta == 2);
    // the quest starts its own challenge here; it isn't started from the host's
    CHECK(plan_challenge(ChallengeReading{}, host, 0.0, 0).empty());
    steps = plan_challenge(timed({part(5, 10)}, 30.f), host, 0.0, 0);
    CHECK(steps.size() == 1 && steps[0].kind == ChallengeStep::Kind::Clear);
}

TEST(challenge_state_checks_its_values)
{
    CHECK((ChallengeStateMsg{1, ChallengeKind::PostGame, {part(5, 10)}, 30.f}.valid()));
    CHECK((ChallengeStateMsg{0, ChallengeKind::None, {}, 0.f}.valid()));
    CHECK(!(ChallengeStateMsg{0, ChallengeKind::None, {part(5, 10)}, 0.f}.valid()));
    CHECK(!(ChallengeStateMsg{1, ChallengeKind::PostGame, {}, 0.f}.valid()));
    CHECK(!(ChallengeStateMsg{1, ChallengeKind::PostGame, {part(5, 10)}, -1.f}.valid()));
    CHECK(!(ChallengeStateMsg{1, static_cast<ChallengeKind>(9), {part(5, 10)}, 1.f}.valid()));
    CHECK(!part(40, 10).valid());
    CHECK(!part(5, -1).valid());
}
