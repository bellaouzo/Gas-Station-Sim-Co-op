#pragma once
#include "core/Types.h"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

// Lists of ids picked out of a table, each built on first use and again after the table changed. Several
// systems want "every shelf" or "every pump" a few times a second, and the table rarely changes.
class IdIndex
{
  public:
    void changed() { ++m_version; }

    void clear()
    {
        m_lists.clear();
        ++m_version;
    }

    // build() returns the ids for key; it runs only when the list is missing or older than the table.
    template <class Build> const std::vector<NetId>& get(std::string_view key, Build&& build)
    {
        auto it = m_lists.find(key);
        if (it == m_lists.end())
        {
            it = m_lists.emplace(std::string(key), List{}).first;
        }
        if (it->second.version != m_version)
        {
            // build may change the table, so the list is only as new as the table was before it ran
            const std::uint64_t version = m_version;
            it->second.ids = build();
            it->second.version = version;
        }
        return it->second.ids;
    }

  private:
    struct List
    {
        std::uint64_t version{};
        std::vector<NetId> ids;
    };

    std::uint64_t m_version{1};
    std::map<std::string, List, std::less<>> m_lists;
};

} // namespace gsscoop::core
