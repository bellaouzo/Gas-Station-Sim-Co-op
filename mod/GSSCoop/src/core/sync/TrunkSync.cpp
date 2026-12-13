#include "TrunkSync.h"

#include "core/Bytes.h"

#include <algorithm>
#include <utility>

namespace gsscoop::core
{
namespace
{

// Rounding left over from the game's float maths is not money.
constexpr float k_min_money = 0.005f;

} // namespace

Bytes encode_trunk_lock(const TrunkLock& lock)
{
    ByteWriter w;
    w.u32(static_cast<std::uint32_t>(lock.picks));
    w.u8(lock.locked ? 1 : 0);
    return w.take();
}

std::optional<TrunkLock> decode_trunk_lock(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    TrunkLock lock;
    lock.picks = static_cast<std::int32_t>(r.u32());
    const std::uint8_t locked = r.u8();
    if (!r.ok() || !r.at_end() || locked > 1 || lock.picks < -1 || lock.picks > k_max_lock_value)
    {
        return std::nullopt;
    }
    lock.locked = locked == 1;
    return lock;
}

Bytes encode_trunk_fail(const TrunkFail& fail)
{
    ByteWriter w;
    w.u8(static_cast<std::uint8_t>((fail.items_cleared ? 1 : 0) | (fail.quit ? 2 : 0)));
    return w.take();
}

std::optional<TrunkFail> decode_trunk_fail(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    const std::uint8_t flags = r.u8();
    const TrunkFail fail{(flags & 1) != 0, (flags & 2) != 0};
    // A quit that clears nothing changes nothing on the host.
    if (!r.ok() || !r.at_end() || flags > 3 || (fail.quit && !fail.items_cleared))
    {
        return std::nullopt;
    }
    return fail;
}

TrunkFail fail_of(const TrunkLootMsg& host, const TrunkLootMsg& replica)
{
    return TrunkFail{!host.items.empty() && replica.items.empty()};
}

void queue_fail(TrunkFails& queue, NetId vehicle, const TrunkFail& fail)
{
    TrunkFail merged = fail;
    for (auto it = queue.begin(); it != queue.end(); ++it)
    {
        if (it->first == vehicle && it->second.quit && !fail.quit)
        {
            merged.items_cleared = merged.items_cleared || it->second.items_cleared;
            queue.erase(it);
            break;
        }
    }
    queue.emplace_back(vehicle, merged);
}

TrunkLock lock_of(const TrunkLootMsg& trunk)
{
    return TrunkLock{trunk.lock_picks, trunk.locked};
}

bool has_loot(const TrunkLootMsg& trunk)
{
    return trunk.money >= k_min_money || !trunk.items.empty() || !trunk.cards.empty();
}

TrunkLootMsg emptied(TrunkLootMsg trunk)
{
    trunk.looted = true;
    trunk.money = 0.f;
    trunk.items.clear();
    trunk.cards.clear();
    return trunk;
}

namespace
{

void write_entries(ByteWriter& w, const std::vector<TrunkItem>& entries)
{
    const std::size_t n = std::min(entries.size(), k_max_level_loot);
    w.u8(static_cast<std::uint8_t>(n));
    for (std::size_t i = 0; i < n; ++i)
    {
        w.str(entries[i].item_class);
        w.u32(static_cast<std::uint32_t>(entries[i].amount));
    }
}

bool read_entries(ByteReader& r, std::vector<TrunkItem>& out)
{
    const std::uint8_t n = r.u8();
    if (!r.ok() || n > k_max_level_loot)
    {
        return false;
    }
    for (std::uint8_t i = 0; i < n; ++i)
    {
        TrunkItem item;
        item.item_class = r.str();
        item.amount = static_cast<std::int32_t>(r.u32());
        if (!r.ok() || !item.valid() || item.amount > k_max_lock_value)
        {
            return false;
        }
        out.push_back(std::move(item));
    }
    return true;
}

} // namespace

Bytes encode_level_loot(const LevelLoot& loot)
{
    ByteWriter w;
    write_entries(w, loot.items);
    write_entries(w, loot.cards);
    return w.take();
}

std::optional<LevelLoot> decode_level_loot(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    LevelLoot loot;
    if (!read_entries(r, loot.items) || !read_entries(r, loot.cards) || !r.at_end())
    {
        return std::nullopt;
    }
    return loot;
}

std::vector<TrunkItem> items_gained(const std::map<std::string, std::int32_t>& before,
                                    const std::map<std::string, std::int32_t>& after)
{
    std::vector<TrunkItem> out;
    for (const auto& [item, amount] : after)
    {
        const auto it = before.find(item);
        const std::int32_t had = it == before.end() ? 0 : it->second;
        if (amount > had && !item.empty())
        {
            out.push_back(TrunkItem{item, amount - had});
        }
    }
    return out;
}

TrunkLock merge_lock(const TrunkLock& host, const TrunkLock& reported)
{
    return TrunkLock{std::min(host.picks, reported.picks), host.locked && reported.locked};
}

std::optional<TrunkLootMsg> TrunkHost::observe(const TrunkLootMsg& read)
{
    const TrunkLootMsg state = looted(read.vehicle) ? emptied(read) : read;
    const auto it = m_sent.find(state.vehicle);
    if (it != m_sent.end() && it->second == state)
    {
        return std::nullopt;
    }
    m_sent[state.vehicle] = state;
    return state;
}

void TrunkHost::keep_only(const std::set<NetId>& live)
{
    std::erase_if(m_sent, [&](const auto& kv) { return !live.contains(kv.first); });
    std::erase_if(m_looted, [&](NetId id) { return !live.contains(id); });
}

std::vector<TrunkLootMsg> TrunkHost::snapshot() const
{
    std::vector<TrunkLootMsg> out;
    out.reserve(m_sent.size());
    for (const auto& [id, state] : m_sent)
    {
        out.push_back(state);
    }
    return out;
}

bool TrunkHost::grant(const TrunkLootMsg& current)
{
    if (current.vehicle == k_no_entity || looted(current.vehicle) || !has_loot(current))
    {
        return false;
    }
    m_looted.insert(current.vehicle);
    return true;
}

bool TrunkHost::grant_open(NetId trunk)
{
    if (trunk == k_no_entity || looted(trunk))
    {
        return false;
    }
    m_looted.insert(trunk);
    return true;
}

void TrunkHost::clear()
{
    m_sent.clear();
    m_looted.clear();
}

void TrunkClient::on_state(const TrunkLootMsg& msg)
{
    Entry& e = m_trunks[msg.vehicle];
    e.state = msg;
    e.dirty = true;
    e.reported.reset();
}

const TrunkLootMsg* TrunkClient::find(NetId vehicle) const
{
    const auto it = m_trunks.find(vehicle);
    return it == m_trunks.end() ? nullptr : &it->second.state;
}

std::vector<NetId> TrunkClient::ids() const
{
    std::vector<NetId> out;
    out.reserve(m_trunks.size());
    for (const auto& [id, e] : m_trunks)
    {
        out.push_back(id);
    }
    return out;
}

bool TrunkClient::dirty(NetId vehicle) const
{
    const auto it = m_trunks.find(vehicle);
    return it != m_trunks.end() && it->second.dirty;
}

void TrunkClient::written(NetId vehicle)
{
    if (const auto it = m_trunks.find(vehicle); it != m_trunks.end())
    {
        it->second.dirty = false;
    }
}

void TrunkClient::rewrite(NetId vehicle)
{
    if (const auto it = m_trunks.find(vehicle); it != m_trunks.end())
    {
        it->second.dirty = true;
        it->second.reported.reset();
    }
}

void TrunkClient::forget(NetId vehicle)
{
    m_trunks.erase(vehicle);
    m_asking.erase(vehicle);
    m_allowed.erase(vehicle);
}

std::optional<TrunkLock> TrunkClient::lock_report(NetId vehicle, const TrunkLock& seen)
{
    const auto it = m_trunks.find(vehicle);
    if (it == m_trunks.end() || it->second.dirty)
    {
        return std::nullopt;
    }
    Entry& e = it->second;
    if (seen == lock_of(e.state))
    {
        e.reported.reset();
        return std::nullopt;
    }
    if (e.reported == seen)
    {
        return std::nullopt;
    }
    e.reported = seen;
    return seen;
}

bool TrunkClient::has_items(NetId vehicle) const
{
    const auto it = m_trunks.find(vehicle);
    return it != m_trunks.end() && !it->second.state.items.empty();
}

void TrunkClient::clear()
{
    m_trunks.clear();
    m_asking.clear();
    m_allowed.clear();
}

} // namespace gsscoop::core
