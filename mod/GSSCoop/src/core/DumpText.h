#pragma once
// Text for the state dump and the extra logging. Plain data in, lines out.
#include "core/HookTable.h"
#include "core/sync/EntityTable.h"
#include "core/sync/StockSync.h"
#include "core/Types.h"

#include <functional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

// The text after the last dot: "Cola_C" for a path ending in ".Cola_C"
std::string_view short_path(std::string_view path);
// "Cola_C=5, Chips_C=3", or "empty"
std::string counts_text(const StockCounts& counts);
// "3, 7, 12"
std::string id_list(const std::set<NetId>& ids);

// A count of each state, then one line per hook.
std::vector<std::string> hook_lines(const HookTable& hooks);
// A count of bound and unbound entities, then one line per entity. live says whether its actor still exists.
std::vector<std::string> entity_lines(const EntityTable& table, const std::function<bool(NetId)>& live);

} // namespace gsscoop::core
