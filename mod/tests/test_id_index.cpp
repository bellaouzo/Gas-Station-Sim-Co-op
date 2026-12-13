#include "Check.h"
#include "core/sync/IdIndex.h"

#include <vector>

using namespace gsscoop::core;

TEST(id_index_builds_a_list_once_until_the_table_changes)
{
    IdIndex index;
    int builds = 0;
    std::vector<NetId> table{3, 5};
    const auto build = [&] {
        ++builds;
        return table;
    };
    CHECK_EQ(index.get("shelves", build).size(), std::size_t{2});
    CHECK_EQ(index.get("shelves", build).size(), std::size_t{2});
    CHECK_EQ(builds, 1);
    table.push_back(8);
    CHECK_EQ(index.get("shelves", build).size(), std::size_t{2}); // nobody said it changed
    index.changed();
    CHECK_EQ(index.get("shelves", build).size(), std::size_t{3});
    CHECK_EQ(builds, 2);
}

TEST(id_index_keeps_lists_apart_by_key)
{
    IdIndex index;
    int pumps = 0;
    CHECK_EQ(index.get("shelves", [] { return std::vector<NetId>{1, 2}; }).size(), std::size_t{2});
    const auto build_pumps = [&] {
        ++pumps;
        return std::vector<NetId>{9};
    };
    CHECK_EQ(index.get("pumps", build_pumps).size(), std::size_t{1});
    CHECK_EQ(index.get("shelves", [] { return std::vector<NetId>{}; }).size(), std::size_t{2});
    index.changed();
    CHECK_EQ(index.get("shelves", [] { return std::vector<NetId>{}; }).size(), std::size_t{0});
    CHECK_EQ(index.get("pumps", build_pumps).size(), std::size_t{1});
    CHECK_EQ(pumps, 2);
    index.clear();
    CHECK_EQ(index.get("pumps", build_pumps).size(), std::size_t{1});
    CHECK_EQ(pumps, 3);
}

TEST(id_index_builds_again_when_the_table_changed_during_a_build)
{
    IdIndex index;
    int builds = 0;
    const auto build = [&] {
        if (++builds == 1)
        {
            index.changed();
        }
        return std::vector<NetId>{static_cast<NetId>(builds)};
    };
    index.get("a", build);
    CHECK_EQ(index.get("a", build).front(), NetId{2});
    CHECK_EQ(index.get("a", build).front(), NetId{2});
    CHECK_EQ(builds, 2);
}
