#pragma once
#include "core/protocol/ItemMessages.h"
#include "core/Types.h"

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace gsscoop::core
{

struct ItemRecord
{
    std::string item_class;
    Vec3 pos;
    Rot3 rot;
    PlayerId owner{k_no_player};
    ItemPhase phase{ItemPhase::Resting};
};

enum class ItemVerdict
{
    Accepted,
    Refused,
    Unknown,
};

// Every shared item and who owns it. On the host it decides: one holder per item, and only the owner
// moves, releases or removes it. On a client it mirrors the host's ItemSpawn and ItemState.
class ItemTable
{
  public:
    void put(NetId id, ItemRecord record);
    void remove(NetId id);
    void clear() { m_items.clear(); }

    // Host. Held wins over a resting item or one still moving after someone else let go of it.
    ItemVerdict update(PlayerId from, NetId id, ItemPhase phase, const Vec3& pos, const Rot3& rot);
    // A streamed pose; false unless from owns the item.
    bool move(PlayerId from, NetId id, const Vec3& pos, const Rot3& rot);
    // False unless from owns the item.
    bool remove_by(PlayerId from, NetId id);
    // A leaving player's items become to's, as moving, so to's game lets them fall and reports where.
    std::vector<NetId> hand_over(PlayerId from, PlayerId to);

    // Client.
    void set_state(const ItemStateMsg& state);

    const ItemRecord* find(NetId id) const;
    // Someone other than player has it in their hands.
    bool held_by_other(NetId id, PlayerId player) const;
    ItemStateMsg state_msg(NetId id, bool refused = false) const;
    std::vector<ItemSpawnMsg> snapshot() const;
    std::vector<NetId> ids() const;
    // Items held or still moving, except the one in local's own hands: the host's save can't place them yet.
    std::size_t unsettled(PlayerId local) const;
    std::size_t size() const { return m_items.size(); }

  private:
    std::map<NetId, ItemRecord> m_items;
};

} // namespace gsscoop::core
