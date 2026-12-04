#include "Check.h"
#include "core/tools/ToolRows.h"

#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

ToolRow row(std::string name, std::string meta, ToolCategory category = ToolCategory::Items)
{
    ToolRow r;
    r.id = name;
    r.name = std::move(name);
    r.meta = std::move(meta);
    r.category = category;
    return r;
}

std::vector<ToolRow> sample()
{
    return {row("Cola Can 330ml", "Drinks, shelf product"),
            row("Cherry Cola", "Drinks, shelf product"),
            row("Cola Gummies", "Snacks, shelf product"),
            row("Broom", "Tool, into your hands"),
            row("Money", "Shared wallet", ToolCategory::Money),
            row("Gas Station", "Building level", ToolCategory::Upgrades)};
}

} // namespace

TEST(tool_search_is_case_insensitive_and_ranks_name_starts_first)
{
    const auto rows = sample();
    const auto found = search_rows(rows, "COLA", std::nullopt);
    CHECK_EQ(found.size(), std::size_t{3});
    CHECK_EQ(rows[found[0]].name, std::string("Cola Can 330ml"));
    CHECK_EQ(rows[found[2]].name, std::string("Cherry Cola")); // word start, not a prefix
}

TEST(tool_search_needs_every_word)
{
    const auto rows = sample();
    const auto found = search_rows(rows, "cola snacks", std::nullopt);
    CHECK_EQ(found.size(), std::size_t{1});
    CHECK_EQ(rows[found[0]].name, std::string("Cola Gummies"));
    CHECK(search_rows(rows, "cola lemon", std::nullopt).empty());
}

TEST(tool_search_matches_initials_and_meta)
{
    const auto rows = sample();
    auto found = search_rows(rows, "cc", std::nullopt);
    CHECK(!found.empty());
    CHECK_EQ(rows[found[0]].name, std::string("Cola Can 330ml"));
    found = search_rows(rows, "wallet", std::nullopt);
    CHECK_EQ(found.size(), std::size_t{1});
    CHECK_EQ(rows[found[0]].name, std::string("Money"));
    CHECK_EQ(match_score(rows[3], "x"), 0);
}

TEST(tool_search_without_query_lists_the_category)
{
    const auto rows = sample();
    CHECK_EQ(search_rows(rows, "  ", ToolCategory::Items).size(), std::size_t{4});
    CHECK_EQ(search_rows(rows, "", std::nullopt).size(), rows.size());
    CHECK_EQ(search_rows(rows, "", ToolCategory::Players).size(), std::size_t{0});
}

TEST(tool_search_whole_name_beats_a_longer_one)
{
    const std::vector<ToolRow> rows{row("Cola Can", ""), row("Cola", "")};
    const auto found = search_rows(rows, "cola", std::nullopt);
    CHECK_EQ(rows[found[0]].name, std::string("Cola"));
}

TEST(tool_pretty_names)
{
    CHECK_EQ(pretty_name("Gas_Station_1_BP_C"), std::string("Gas Station 1"));
    CHECK_EQ(pretty_name("BP_CarWash_C"), std::string("Car Wash"));
    CHECK_EQ(pretty_name("Garage_BP_C"), std::string("Garage"));
    CHECK_EQ(pretty_name("Diner"), std::string("Diner"));
    CHECK_EQ(pretty_name(""), std::string(""));
}

TEST(tool_grouped_numbers)
{
    CHECK_EQ(grouped(48210.0), std::string("48,210"));
    CHECK_EQ(grouped(999.4), std::string("999"));
    CHECK_EQ(grouped(1000000.0), std::string("1,000,000"));
    CHECK_EQ(grouped(-2500.0), std::string("-2,500"));
    CHECK_EQ(grouped(0.2), std::string("0"));
}
