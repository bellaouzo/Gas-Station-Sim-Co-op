#pragma once
// Shelves and decorations placed, moved and removed in construction mode (docs/systems/building.md,
// "Implemented: placing"). The host names every piece; each machine pairs the names with its own actors.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/Checks.h"
#include "core/protocol/PlacementMessages.h"
#include "core/sync/EntityTable.h"
#include "core/Types.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace gsscoop::core
{

// A client put down a new piece; args: PlaceArgs. The host spawns its own and answers with PieceSpawn.
inline constexpr ActionId k_action_place_piece = 130;
// A client moved a piece; the entity is the piece, args: MoveArgs.
inline constexpr ActionId k_action_move_piece = 131;
// A client stored or removed a piece; the entity is the piece.
inline constexpr ActionId k_action_remove_piece = 132;

struct PlaceArgs
{
    std::uint32_t token{};
    std::string piece_class;
    Vec3 pos;
    Rot3 rot;

    static constexpr auto k_fields =
        std::tuple{&PlaceArgs::token, &PlaceArgs::piece_class, &PlaceArgs::pos, &PlaceArgs::rot};
    bool valid() const { return token != 0 && !piece_class.empty() && plausible_pos(pos) && finite_rot(rot); }
};

struct MoveArgs
{
    Vec3 pos;
    Rot3 rot;

    static constexpr auto k_fields = std::tuple{&MoveArgs::pos, &MoveArgs::rot};
    bool valid() const { return plausible_pos(pos) && finite_rot(rot); }
};

Bytes encode_place(const PlaceArgs& args);
std::optional<PlaceArgs> decode_place(std::span<const std::uint8_t> data);
Bytes encode_move(const MoveArgs& args);
std::optional<MoveArgs> decode_move(std::span<const std::uint8_t> data);

// Only /Game/ and plugin content classes, never /Script/ natives or anything that isn't an object path.
bool plausible_piece_class(const std::string& path);

struct PieceRecord
{
    std::string piece_class;
    Vec3 pos;
    Rot3 rot;
    bool from_level{}; // the actor came with a level, not spawned at run time
};

// Within 2 cm and half a degree, comparing orientations rather than rotator fields.
bool same_pose(const PieceRecord& a, const PieceRecord& b);
bool same_pose(const Vec3& a_pos, const Rot3& a_rot, const Vec3& b_pos, const Rot3& b_rot);

PieceSpawnMsg piece_spawn_msg(NetId id, const PieceRecord& record, std::uint32_t token);
PieceRecord record_of(const PieceSpawnMsg& msg);

// One actor a scan found on this machine.
struct PieceSeen
{
    EntityHandle handle{};
    PieceRecord record;
    bool settled{true};    // not a ghost, not in construction mode, not in the local player's hands
    bool persistent{true}; // in the persistent level, which never unloads
};

// Gone from the world means stored or removed, not that its level unloaded.
bool removable(const PieceSeen& seen);

struct PieceMatch
{
    NetId id{k_no_entity};
    EntityHandle handle{};
};

// Pairs each record with the nearest seen actor of the same class within tolerance (cm), closest pairs first.
std::vector<PieceMatch> match_pieces(const std::map<NetId, PieceRecord>& wanted, const std::vector<PieceSeen>& seen,
                                     float tolerance);

class PlacementSync
{
  public:
    void clear();

    // Both sides. put keeps a binding the id already has.
    void put(NetId id, PieceRecord record);
    void set_pose(NetId id, const Vec3& pos, const Rot3& rot);
    // Where the actor stood right after this machine put it where another machine said. While a scan
    // still finds it there it hasn't been moved by a player here, even if the game kept it elsewhere.
    // put, set_pose and bind forget it.
    void applied(NetId id, const Vec3& pos, const Rot3& rot);
    void bind(NetId id, EntityHandle handle, bool removable);
    void remove(NetId id);
    const PieceRecord* find(NetId id) const;
    NetId id_of(EntityHandle handle) const;
    std::optional<EntityHandle> handle_of(NetId id) const;
    bool removable(NetId id) const;
    std::vector<NetId> ids() const;
    std::size_t size() const { return m_records.size(); }

    // Bound ids whose actor was not in this scan.
    std::vector<NetId> vanished(const std::vector<PieceSeen>& scan) const;
    // Settled actors that have no id.
    std::vector<PieceSeen> strangers(const std::vector<PieceSeen>& scan) const;
    // Bound, settled actors that stand somewhere other than their record says; the record is not changed.
    std::vector<std::pair<NetId, PieceSeen>> moved(const std::vector<PieceSeen>& scan) const;
    // Client: records this machine has no actor for yet.
    std::map<NetId, PieceRecord> unbound() const;

    // Client: run-time strangers that have stayed unnamed for grace seconds, each once. Ignored handles
    // never come back; forget_stranger lets one come back again.
    std::vector<PieceSeen> due(const std::vector<PieceSeen>& strangers, double now, double grace);
    void ignore(EntityHandle handle) { m_ignored.insert(handle); }
    bool ignored(EntityHandle handle) const { return m_ignored.contains(handle); }
    void forget_stranger(EntityHandle handle);

    // Client: tokens for the pieces it asks the host to place. The player id in the top byte keeps them unique.
    std::uint32_t next_token(PlayerId local);
    void expect(std::uint32_t token, EntityHandle handle) { m_tokens[token] = handle; }
    std::optional<EntityHandle> take_token(std::uint32_t token);

  private:
    struct Entry
    {
        PieceRecord record;
        std::optional<EntityHandle> handle;
        std::optional<PieceRecord> applied;
        bool removable{true};
    };

    std::map<NetId, Entry> m_records;
    std::unordered_map<EntityHandle, NetId> m_by_handle;
    std::unordered_map<EntityHandle, double> m_first_seen;
    std::unordered_set<EntityHandle> m_returned;
    std::unordered_set<EntityHandle> m_ignored;
    std::map<std::uint32_t, EntityHandle> m_tokens;
    std::uint32_t m_next_token{};
};

} // namespace gsscoop::core
