#pragma once
#include "core/protocol/EntityMessages.h"
#include "core/Types.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace gsscoop::core
{

struct EntityDesc
{
    EntityKind kind{EntityKind::Path};
    std::string key;
    Vec3 pos;
};

inline bool same_desc(const EntityDesc& a, const EntityDesc& b)
{
    return a.kind == b.kind && a.key == b.key && a.pos.x == b.pos.x && a.pos.y == b.pos.y && a.pos.z == b.pos.z;
}

// Handles are opaque to core; the game layer uses the actor's address.
using EntityHandle = std::uint64_t;

class EntityTable
{
  public:
    NetId allocate() { return m_next++; }

    void put(NetId id, EntityDesc desc);
    // A handle belongs to one id at most: binding it again moves it.
    bool bind(NetId id, EntityHandle handle);
    void unbind(NetId id);
    void remove(NetId id);
    void clear();

    const EntityDesc* desc(NetId id) const;
    std::optional<EntityHandle> handle(NetId id) const;
    NetId id_of(EntityHandle handle) const;

    std::vector<NetId> ids() const;
    std::vector<NetId> unbound() const;
    std::size_t size() const { return m_entries.size(); }
    std::size_t bound_count() const { return m_by_handle.size(); }

  private:
    struct Entry
    {
        EntityDesc desc;
        std::optional<EntityHandle> handle;
    };

    NetId m_next{1};
    std::map<NetId, Entry> m_entries;
    std::unordered_map<EntityHandle, NetId> m_by_handle;
};

// Nearest candidate within tolerance (same units as pos), or nullopt. Callers pre-filter by class.
std::optional<std::size_t> match_placed(const Vec3& pos, std::span<const Vec3> candidates, float tolerance);

} // namespace gsscoop::core
