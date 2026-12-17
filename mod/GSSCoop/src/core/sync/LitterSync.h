#pragma once
// Trash and dirt lying in the world (docs/systems/maintenance.md, "Implemented: trash and dirt"). The host
// names every piece; each machine pairs the names with its own actors.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/LitterMessages.h"
#include "core/sync/EntityTable.h"
#include "core/Types.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace gsscoop::core
{

// A client asks the host to remove a piece its player cleaned up; the entity is the piece's id.
inline constexpr ActionId k_action_litter_clean = 40;

struct LitterRecord
{
    std::string item_class;
    Vec3 pos;
    Rot3 rot;
    Vec3 scale{1.f, 1.f, 1.f};
    std::optional<LitterDecal> decal; // graffiti only
};

LitterSpawnMsg spawn_msg(NetId id, const LitterRecord& record, std::uint32_t token);
LitterRecord record_of(const LitterSpawnMsg& msg);
// A fake graffiti decal goes away by itself on every machine, so a client doesn't report it as cleaned.
bool reports_clean(const LitterRecord& record);

// One actor a scan found on this machine.
struct LitterSeen
{
    EntityHandle handle{};
    LitterRecord record;
    bool loose{true}; // not attached to anything (a hand)
};

struct LitterMatch
{
    NetId id{k_no_entity};
    EntityHandle handle{};
};

// Pairs each record with the nearest seen actor of the same class within tolerance (cm), closest pairs first.
// Each actor is used once.
std::vector<LitterMatch> match_litter(const std::map<NetId, LitterRecord>& wanted, const std::vector<LitterSeen>& seen,
                                      float tolerance);

class LitterSync
{
  public:
    void clear();

    // Both sides: which local actor is which piece.
    void put(NetId id, LitterRecord record);
    void bind(NetId id, EntityHandle handle);
    // Where a known piece lies now, after something moved it.
    void move(NetId id, const Vec3& pos, const Rot3& rot);
    // Drops the piece and its actor.
    void remove(NetId id);
    const LitterRecord* find(NetId id) const;
    NetId id_of(EntityHandle handle) const;
    std::optional<EntityHandle> handle_of(NetId id) const;
    std::vector<NetId> ids() const;
    std::size_t size() const { return m_records.size(); }

    // The class of the live actor behind a handle, or null if no such actor is there now.
    using ClassOf = std::function<const std::string*(EntityHandle)>;

    // Ids whose actor was not in this scan (or is now another class), and the scanned actors that have no id.
    std::vector<NetId> vanished(const std::vector<LitterSeen>& scan) const;
    // The same from a lookup, for a scan that keeps its records where they are.
    std::vector<NetId> vanished(const ClassOf& class_of) const;
    std::vector<LitterSeen> strangers(const std::vector<LitterSeen>& scan) const;
    // Client: the records this machine has no actor for yet.
    std::map<NetId, LitterRecord> unbound() const;

    // Client: strangers that have stayed unnamed for grace seconds (first seen at now on the first call).
    // Each comes back once; forget_stranger lets a handle come back again.
    std::vector<LitterSeen> due(const std::vector<LitterSeen>& strangers, double now, double grace);
    void forget_stranger(EntityHandle handle);
    // Client: how many of the strangers last given to due() have come back from it.
    std::size_t announced() const { return m_returned.size(); }
    // Strangers lying within cm of where the previous call saw them. A piece still falling or being carried
    // is named once it lies still, not where it was in the air.
    std::vector<LitterSeen> settled(const std::vector<LitterSeen>& strangers, float cm);

    // Client: tokens for the strangers it announces. The player id in the top byte keeps them unique.
    std::uint32_t next_token(PlayerId local);
    void expect(std::uint32_t token, EntityHandle handle) { m_tokens[token] = handle; }
    std::optional<EntityHandle> take_token(std::uint32_t token);

  private:
    struct Entry
    {
        LitterRecord record;
        std::optional<EntityHandle> handle;
    };

    std::map<NetId, Entry> m_records;
    std::unordered_map<EntityHandle, NetId> m_by_handle;
    std::unordered_map<EntityHandle, double> m_first_seen;
    std::unordered_set<EntityHandle> m_returned;
    std::unordered_map<EntityHandle, Vec3> m_last_pos;
    std::map<std::uint32_t, EntityHandle> m_tokens;
    std::uint32_t m_next_token{};
};

} // namespace gsscoop::core
