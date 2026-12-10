#include "DumpText.h"

#include "core/protocol/EntityMessages.h"

#include <format>

namespace gsscoop::core
{
namespace
{

const char* state_text(HookState state)
{
    switch (state)
    {
    case HookState::Active:
        return "active";
    case HookState::Unsupported:
        return "unsupported";
    case HookState::Pending:
        break;
    }
    return "pending";
}

} // namespace

std::string_view short_path(std::string_view path)
{
    const auto cut = path.find_last_of("./");
    return cut == std::string_view::npos ? path : path.substr(cut + 1);
}

std::string counts_text(const StockCounts& counts)
{
    std::string out;
    for (const auto& [item, amount] : counts)
    {
        out += std::format("{}{}={}", out.empty() ? "" : ", ", short_path(item), amount);
    }
    return out.empty() ? "empty" : out;
}

std::string id_list(const std::set<NetId>& ids)
{
    std::string out;
    for (const NetId id : ids)
    {
        out += std::format("{}{}", out.empty() ? "" : ", ", id);
    }
    return out;
}

std::vector<std::string> hook_lines(const HookTable& hooks)
{
    std::vector<std::string> out;
    out.push_back(std::format("hooks: {} active, {} pending, {} unsupported", hooks.count(HookState::Active),
                              hooks.count(HookState::Pending), hooks.count(HookState::Unsupported)));
    for (HookId id = 0; id < hooks.size(); ++id)
    {
        out.push_back(std::format("hook {} [{}] {}", state_text(hooks.state(id)), hooks.system(id), hooks.path(id)));
    }
    return out;
}

std::vector<std::string> entity_lines(const EntityTable& table, const std::function<bool(NetId)>& live)
{
    std::vector<std::string> out;
    const auto unbound = table.unbound();
    out.push_back(std::format("entities: {}, {} bound, {} unbound", table.size(), table.bound_count(), unbound.size()));
    for (const NetId id : table.ids())
    {
        const EntityDesc* desc = table.desc(id);
        if (!desc)
        {
            continue;
        }
        const char* state = !table.handle(id) ? "unbound" : live(id) ? "bound" : "bound, actor gone";
        if (desc->kind == EntityKind::Placed)
        {
            out.push_back(std::format("entity {} {}: placed {} at ({:.0f}, {:.0f}, {:.0f})", id, state, desc->key,
                                      desc->pos.x, desc->pos.y, desc->pos.z));
        }
        else
        {
            out.push_back(std::format("entity {} {}: {}", id, state, desc->key));
        }
    }
    return out;
}

} // namespace gsscoop::core
