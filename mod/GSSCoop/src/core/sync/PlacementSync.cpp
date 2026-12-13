#include "PlacementSync.h"

#include "core/Bytes.h"
#include "core/protocol/Fields.h"
#include "core/Rotation.h"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>

namespace gsscoop::core
{
namespace
{

constexpr float k_pose_cm = 2.f;
constexpr float k_pose_deg = 0.5f;

float distance(const Vec3& a, const Vec3& b)
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

template <class T> Bytes encode_args(const T& args)
{
    ByteWriter w;
    write(w, args);
    return w.take();
}

template <class T> std::optional<T> decode_args(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    T args;
    if (!read(r, args) || !r.ok() || !r.at_end() || !args.valid())
    {
        return std::nullopt;
    }
    return args;
}

} // namespace

Bytes encode_place(const PlaceArgs& args)
{
    return encode_args(args);
}

std::optional<PlaceArgs> decode_place(std::span<const std::uint8_t> data)
{
    auto args = decode_args<PlaceArgs>(data);
    return args && plausible_piece_class(args->piece_class) ? args : std::nullopt;
}

Bytes encode_move(const MoveArgs& args)
{
    return encode_args(args);
}

std::optional<MoveArgs> decode_move(std::span<const std::uint8_t> data)
{
    return decode_args<MoveArgs>(data);
}

bool plausible_piece_class(const std::string& path)
{
    const auto dot = path.rfind('.');
    return path.size() > 3 && path.front() == '/' && !path.starts_with("/Script/") && dot != std::string::npos &&
           dot + 1 < path.size() && path.find("..") == std::string::npos && path.find(':') == std::string::npos;
}

bool same_pose(const PieceRecord& a, const PieceRecord& b)
{
    return same_pose(a.pos, a.rot, b.pos, b.rot);
}

bool same_pose(const Vec3& a_pos, const Rot3& a_rot, const Vec3& b_pos, const Rot3& b_rot)
{
    return distance(a_pos, b_pos) <= k_pose_cm && turn_between(a_rot, b_rot) <= k_pose_deg;
}

PieceSpawnMsg piece_spawn_msg(NetId id, const PieceRecord& record, std::uint32_t token)
{
    return PieceSpawnMsg{id, record.piece_class, record.pos, record.rot, token, record.from_level};
}

PieceRecord record_of(const PieceSpawnMsg& msg)
{
    return PieceRecord{msg.piece_class, msg.pos, msg.rot, msg.from_level};
}

bool removable(const PieceSeen& seen)
{
    return !seen.record.from_level || seen.persistent;
}

std::vector<PieceMatch> match_pieces(const std::map<NetId, PieceRecord>& wanted, const std::vector<PieceSeen>& seen,
                                     float tolerance)
{
    struct Pair
    {
        float d;
        NetId id;
        std::size_t index;
    };
    std::vector<Pair> pairs;
    for (const auto& [id, record] : wanted)
    {
        for (std::size_t i = 0; i < seen.size(); ++i)
        {
            if (seen[i].record.piece_class != record.piece_class)
            {
                continue;
            }
            const float d = distance(seen[i].record.pos, record.pos);
            if (d <= tolerance)
            {
                pairs.push_back(Pair{d, id, i});
            }
        }
    }
    std::sort(pairs.begin(), pairs.end(),
              [](const Pair& a, const Pair& b) { return std::tie(a.d, a.id, a.index) < std::tie(b.d, b.id, b.index); });
    std::vector<PieceMatch> out;
    std::vector<bool> used_seen(seen.size());
    std::map<NetId, bool> used_id;
    for (const Pair& p : pairs)
    {
        if (used_seen[p.index] || used_id[p.id])
        {
            continue;
        }
        used_seen[p.index] = true;
        used_id[p.id] = true;
        out.push_back(PieceMatch{p.id, seen[p.index].handle});
    }
    return out;
}

void PlacementSync::clear()
{
    m_records.clear();
    m_by_handle.clear();
    m_first_seen.clear();
    m_returned.clear();
    m_ignored.clear();
    m_tokens.clear();
    m_next_token = 0;
}

void PlacementSync::put(NetId id, PieceRecord record)
{
    Entry& e = m_records[id];
    e.record = std::move(record);
    e.applied.reset();
}

void PlacementSync::set_pose(NetId id, const Vec3& pos, const Rot3& rot)
{
    if (auto it = m_records.find(id); it != m_records.end())
    {
        it->second.record.pos = pos;
        it->second.record.rot = rot;
        it->second.applied.reset();
    }
}

void PlacementSync::applied(NetId id, const Vec3& pos, const Rot3& rot)
{
    if (auto it = m_records.find(id); it != m_records.end())
    {
        it->second.applied = PieceRecord{it->second.record.piece_class, pos, rot, it->second.record.from_level};
    }
}

void PlacementSync::bind(NetId id, EntityHandle handle, bool removable)
{
    auto it = m_records.find(id);
    if (it == m_records.end() || handle == 0)
    {
        return;
    }
    if (auto old = m_by_handle.find(handle); old != m_by_handle.end() && old->second != id)
    {
        m_records[old->second].handle.reset();
    }
    if (it->second.handle)
    {
        m_by_handle.erase(*it->second.handle);
    }
    it->second.handle = handle;
    it->second.applied.reset();
    it->second.removable = removable;
    m_by_handle[handle] = id;
    forget_stranger(handle);
    m_ignored.erase(handle);
}

void PlacementSync::remove(NetId id)
{
    auto it = m_records.find(id);
    if (it == m_records.end())
    {
        return;
    }
    if (it->second.handle)
    {
        m_by_handle.erase(*it->second.handle);
    }
    m_records.erase(it);
}

const PieceRecord* PlacementSync::find(NetId id) const
{
    auto it = m_records.find(id);
    return it == m_records.end() ? nullptr : &it->second.record;
}

NetId PlacementSync::id_of(EntityHandle handle) const
{
    auto it = m_by_handle.find(handle);
    return it == m_by_handle.end() ? k_no_entity : it->second;
}

std::optional<EntityHandle> PlacementSync::handle_of(NetId id) const
{
    auto it = m_records.find(id);
    return it == m_records.end() ? std::nullopt : it->second.handle;
}

bool PlacementSync::removable(NetId id) const
{
    auto it = m_records.find(id);
    return it != m_records.end() && it->second.removable;
}

std::vector<NetId> PlacementSync::ids() const
{
    std::vector<NetId> out;
    out.reserve(m_records.size());
    for (const auto& [id, entry] : m_records)
    {
        out.push_back(id);
    }
    return out;
}

std::vector<NetId> PlacementSync::vanished(const std::vector<PieceSeen>& scan) const
{
    std::unordered_map<EntityHandle, const std::string*> present;
    for (const auto& s : scan)
    {
        present.emplace(s.handle, &s.record.piece_class);
    }
    std::vector<NetId> out;
    for (const auto& [id, entry] : m_records)
    {
        if (!entry.handle)
        {
            continue;
        }
        // A new actor at a freed address is a different piece.
        auto it = present.find(*entry.handle);
        if (it == present.end() || *it->second != entry.record.piece_class)
        {
            out.push_back(id);
        }
    }
    return out;
}

std::vector<PieceSeen> PlacementSync::strangers(const std::vector<PieceSeen>& scan) const
{
    std::vector<PieceSeen> out;
    for (const auto& s : scan)
    {
        if (s.settled && !m_by_handle.contains(s.handle))
        {
            out.push_back(s);
        }
    }
    return out;
}

std::vector<std::pair<NetId, PieceSeen>> PlacementSync::moved(const std::vector<PieceSeen>& scan) const
{
    std::vector<std::pair<NetId, PieceSeen>> out;
    for (const auto& s : scan)
    {
        const auto bound = m_by_handle.find(s.handle);
        const auto it = bound == m_by_handle.end() ? m_records.end() : m_records.find(bound->second);
        if (!s.settled || it == m_records.end() || it->second.record.piece_class != s.record.piece_class)
        {
            continue;
        }
        const Entry& e = it->second;
        if (!same_pose(e.record, s.record) && !(e.applied && same_pose(*e.applied, s.record)))
        {
            out.emplace_back(it->first, s);
        }
    }
    return out;
}

std::map<NetId, PieceRecord> PlacementSync::unbound() const
{
    std::map<NetId, PieceRecord> out;
    for (const auto& [id, entry] : m_records)
    {
        if (!entry.handle)
        {
            out.emplace(id, entry.record);
        }
    }
    return out;
}

std::vector<PieceSeen> PlacementSync::due(const std::vector<PieceSeen>& strangers, double now, double grace)
{
    std::unordered_set<EntityHandle> present;
    std::vector<PieceSeen> out;
    for (const auto& s : strangers)
    {
        if (s.record.from_level || m_ignored.contains(s.handle))
        {
            continue;
        }
        present.insert(s.handle);
        const double first = m_first_seen.try_emplace(s.handle, now).first->second;
        if (now - first >= grace && m_returned.insert(s.handle).second)
        {
            out.push_back(s);
        }
    }
    std::erase_if(m_first_seen, [&](const auto& kv) { return !present.contains(kv.first); });
    std::erase_if(m_returned, [&](EntityHandle h) { return !present.contains(h); });
    return out;
}

void PlacementSync::forget_stranger(EntityHandle handle)
{
    m_first_seen.erase(handle);
    m_returned.erase(handle);
}

std::uint32_t PlacementSync::next_token(PlayerId local)
{
    return (std::uint32_t{local} << 24) | (++m_next_token & 0xFFFFFFu);
}

std::optional<EntityHandle> PlacementSync::take_token(std::uint32_t token)
{
    auto it = m_tokens.find(token);
    if (it == m_tokens.end())
    {
        return std::nullopt;
    }
    const EntityHandle h = it->second;
    m_tokens.erase(it);
    return h;
}

} // namespace gsscoop::core
