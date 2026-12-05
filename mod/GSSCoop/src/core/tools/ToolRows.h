#pragma once
// The rows of the Host tools tab and the search over them.
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

enum class ToolCategory
{
    Money,
    Items,
    Upgrades,
    Unlocks,
    Fuel,
    Customers,
    Maintenance,
    World,
    Players,
    Saves,
};

inline constexpr std::array k_tool_categories{ToolCategory::Money,       ToolCategory::Items, ToolCategory::Upgrades,
                                              ToolCategory::Unlocks,     ToolCategory::Fuel,  ToolCategory::Customers,
                                              ToolCategory::Maintenance, ToolCategory::World, ToolCategory::Players,
                                              ToolCategory::Saves};

const char* category_name(ToolCategory category);

struct ToolRow
{
    std::string id; // stable, used by commands and pins
    ToolCategory category{ToolCategory::Money};
    std::string tag; // two letters shown in the row's square
    std::string name;
    std::string meta;
    std::string have; // current value, may be empty
    std::string verb; // the action button's word
    bool uses_amount{};
};

// 0 when the query doesn't match. Every word of the query must be found in the name or meta, as a
// substring or as the initials of the name's words ("cc" finds "Cola Can").
int match_score(const ToolRow& row, std::string_view query);

// Indexes of the rows to show, best first. With an empty query: the rows of the category (all of them
// without one), in their own order.
std::vector<std::size_t> search_rows(const std::vector<ToolRow>& rows, std::string_view query,
                                     std::optional<ToolCategory> category);

// 48210 becomes "48,210"; rounded to whole units.
std::string grouped(double value);

// "Gas_Station_1_BP_C" becomes "Gas Station 1".
std::string pretty_name(std::string_view raw);

} // namespace gsscoop::core
