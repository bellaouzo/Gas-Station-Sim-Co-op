#include "Check.h"
#include "core/Sweep.h"

#include <map>
#include <vector>

using gsscoop::core::NetId;
using gsscoop::core::Sweep;

TEST(sweep_reads_each_id_once_a_pass_spread_over_frames)
{
    Sweep s(0.5, 0.4);
    std::vector<NetId> ids;
    for (NetId id = 1; id <= 40; ++id)
    {
        ids.push_back(id);
    }
    double now = 10.0;
    CHECK(s.due(now));
    s.begin(ids, now);
    std::map<NetId, int> seen;
    int frames = 0;
    std::size_t most = 0;
    while (s.active())
    {
        const auto part = s.take(now);
        most = std::max(most, part.size());
        for (const NetId id : part)
        {
            ++seen[id];
        }
        ++frames;
        now += 1.0 / 60.0;
    }
    CHECK_EQ(seen.size(), std::size_t{40});
    for (const auto& [id, n] : seen)
    {
        CHECK_EQ(n, 1);
    }
    CHECK(frames >= 20 && frames <= 26); // the pass lasts about spread
    CHECK(most <= 3);
}

TEST(sweep_takes_one_at_once_and_the_rest_by_spread)
{
    Sweep s(0.5, 0.4);
    CHECK(s.due(0.0));
    s.begin({5, 6, 7}, 0.0);
    CHECK(s.take(0.0) == std::vector<NetId>{5});
    CHECK(s.take(0.01).empty());
    CHECK(s.take(0.2) == std::vector<NetId>{6});
    CHECK(s.take(1.0) == std::vector<NetId>{7}); // a slow frame catches up
    CHECK(!s.active());
    CHECK(s.take(1.1).empty());
}

TEST(sweep_starts_passes_once_an_interval)
{
    Sweep s(0.5, 0.4);
    CHECK(s.due(0.0));
    s.begin({1}, 0.0);
    CHECK(!s.due(0.01)); // still in its pass
    CHECK(s.take(0.01) == std::vector<NetId>{1});
    CHECK(!s.due(0.3));
    double now = 0.3;
    while (!s.due(now))
    {
        now += 0.01;
    }
    CHECK(now <= 1.0 + 1e-9);
    s.begin({}, now);
    CHECK(!s.active());
    CHECK(!s.due(now + 0.01));
    s.reset();
    CHECK(s.due(now + 0.02));
}
