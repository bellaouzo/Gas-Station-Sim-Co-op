#pragma once
// Stickers sprayed with the airbrush (docs/systems/tools.md, "Implemented: airbrush stickers"). The host names
// every sticker; each machine pairs the names with its own actors the way litter is paired.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/DecalMessages.h"
#include "core/sync/LitterSync.h"
#include "core/Types.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::core
{

// A client asks the host to remove a sticker its player took off; the entity is the sticker's id.
inline constexpr ActionId k_action_decal_remove = 200;

// A sticker as litter matching sees it: its class and where its actor stands.
LitterRecord place_of(const std::string& decal_class, const Vec3& pos);
LitterRecord place_of(const PlayerDecalLook& look);

class PlayerDecalSync
{
  public:
    void clear();

    void put(NetId id, PlayerDecalLook look);
    void bind(NetId id, EntityHandle handle) { m_table.bind(id, handle); }
    void remove(NetId id);
    const PlayerDecalLook* find(NetId id) const;
    NetId id_of(EntityHandle handle) const { return m_table.id_of(handle); }
    std::optional<EntityHandle> handle_of(NetId id) const { return m_table.handle_of(id); }
    std::vector<NetId> ids() const { return m_table.ids(); }
    std::size_t size() const { return m_looks.size(); }

    std::vector<NetId> vanished(const std::vector<LitterSeen>& scan) const { return m_table.vanished(scan); }
    std::vector<LitterSeen> strangers(const std::vector<LitterSeen>& scan) const { return m_table.strangers(scan); }
    // Client: pairs each sticker without an actor with the closest unnamed one of the same class within cm
    // and binds the pairs. Returns the ids still without an actor.
    std::vector<NetId> bind_nearby(const std::vector<LitterSeen>& scan, float cm);

    std::vector<LitterSeen> settled(const std::vector<LitterSeen>& strangers, float cm)
    {
        return m_table.settled(strangers, cm);
    }
    std::vector<LitterSeen> due(const std::vector<LitterSeen>& strangers, double now, double grace)
    {
        return m_table.due(strangers, now, grace);
    }
    std::uint32_t next_token(PlayerId local) { return m_table.next_token(local); }
    void expect(std::uint32_t token, EntityHandle handle) { m_table.expect(token, handle); }
    std::optional<EntityHandle> take_token(std::uint32_t token) { return m_table.take_token(token); }

  private:
    LitterSync m_table;
    std::map<NetId, PlayerDecalLook> m_looks;
};

} // namespace gsscoop::core
