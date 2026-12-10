#include "PuppetLookPick.h"

namespace gsscoop::core
{

std::string pick_puppet_look(const std::vector<std::string>& usable,
                             const std::set<std::string, std::less<>>& npc_classes, PlayerId id)
{
    std::vector<const std::string*> free;
    for (const auto& look : usable)
    {
        if (!npc_classes.contains(look))
        {
            free.push_back(&look);
        }
    }
    if (free.empty())
    {
        for (const auto& look : usable)
        {
            free.push_back(&look);
        }
    }
    if (free.empty())
    {
        return {};
    }
    const std::size_t slot = id > 0 ? id - 1u : 0u;
    return *free[slot % free.size()];
}

} // namespace gsscoop::core
