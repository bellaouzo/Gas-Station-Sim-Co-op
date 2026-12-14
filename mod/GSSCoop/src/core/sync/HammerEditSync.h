#pragma once
// Roofs, floors, register queue points and register styles changed with the hammer (docs/systems/building.md,
// "Implemented: roofs, floors and queue points"). Each machine reads its own state; the host's value wins.
#include "core/Bytes.h"
#include "core/protocol/ActionMessages.h"
#include "core/protocol/HammerMessages.h"
#include "core/Types.h"

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

// A client changed something with its hammer and its own game has made the change; the host makes it too.
// Args: RoofLevelMsg.
inline constexpr ActionId k_action_set_roof = 193;
// Args: FloorMaterialMsg.
inline constexpr ActionId k_action_set_floor = 194;
// Entity: the register. Args: QueuePointsMsg with cash_desk left 0.
inline constexpr ActionId k_action_set_queue = 195;
// Entity: the register. Args: RegisterStyle.
inline constexpr ActionId k_action_set_register_style = 196;

Bytes encode_roof_arg(const RoofLevelMsg& roof);
std::optional<RoofLevelMsg> decode_roof_arg(std::span<const std::uint8_t> data);
Bytes encode_floor_arg(const FloorMaterialMsg& floor);
std::optional<FloorMaterialMsg> decode_floor_arg(std::span<const std::uint8_t> data);
Bytes encode_queue_arg(const std::vector<QueuePoint>& points);
std::optional<std::vector<QueuePoint>> decode_queue_arg(std::span<const std::uint8_t> data);
Bytes encode_style_arg(const RegisterStyle& style);
std::optional<RegisterStyle> decode_style_arg(std::span<const std::uint8_t> data);

// A gas station roof sublevel by its short name (Roof_GableWood_Level_2). The hammer swaps them through
// UnlockedMaps, so the map sync leaves them to the roof sync.
bool is_roof_level(std::string_view level);

// The actor tag of each floor kind.
const char* floor_tag(std::uint8_t kind);

// What a hammer edit changes compares as equal: names exactly, queue points within a centimetre and a
// fraction of a degree, since a point read back from the game isn't bit for bit what was written, and
// register colours within a thousandth.
bool same_value(const std::string& a, const std::string& b);
bool same_value(const std::vector<QueuePoint>& a, const std::vector<QueuePoint>& b);
bool same_value(const RegisterStyle& a, const RegisterStyle& b);

// Per edited thing (the roof, a floor kind, a register): what this machine has, whether its player just
// changed it with the hammer, and on a client the host's value to follow.
template <class Key, class Value> class HammerEditSync
{
  public:
    // Open in a hammer this long ago still counts as the player's when the value changes.
    static constexpr double k_touch_window = 5.0;
    // The change that follows the mod making one is the mod's, not the player's.
    static constexpr double k_apply_window = 5.0;
    // Tries at one host value before giving up on it until the host sends another.
    static constexpr int k_max_tries = 3;

    void clear()
    {
        m_known.clear();
        m_touched.clear();
        m_applying.clear();
        m_host.clear();
    }

    // A hammer here has it open now.
    void touched(const Key& key, double now) { m_touched[key] = now; }
    // The mod is changing it now.
    void applying(const Key& key, double now) { m_applying[key] = now; }

    // A reading of it while no hammer here has it open. True when the value changed while the hammer had it
    // open: this player's own change. The first reading is only remembered.
    bool seen(const Key& key, const Value& value, double now)
    {
        auto it = m_known.find(key);
        if (it == m_known.end())
        {
            m_known.emplace(key, value);
            return false;
        }
        if (same_value(it->second, value))
        {
            return false;
        }
        it->second = value;
        if (within(m_applying, key, now, k_apply_window))
        {
            m_applying.erase(key);
            return false;
        }
        return within(m_touched, key, now, k_touch_window);
    }
    std::optional<Value> known(const Key& key) const
    {
        auto it = m_known.find(key);
        return it == m_known.end() ? std::nullopt : std::optional<Value>(it->second);
    }
    const std::map<Key, Value>& all_known() const { return m_known; }

    // Client: the host's value, or this player's own change, which the host takes.
    void on_host(const Key& key, const Value& value) { m_host[key] = Remote{value, 0}; }
    std::optional<Value> host_value(const Key& key) const
    {
        auto it = m_host.find(key);
        return it == m_host.end() ? std::nullopt : std::optional<Value>(it->second.value);
    }
    // Client: the host's value when it differs from what is here and is worth a try. Each call counts as one.
    std::optional<Value> due(const Key& key, const Value& here)
    {
        auto it = m_host.find(key);
        if (it == m_host.end() || same_value(here, it->second.value) || it->second.tries >= k_max_tries)
        {
            return std::nullopt;
        }
        ++it->second.tries;
        return it->second.value;
    }
    // Client: the host's value was made here. Later local changes (an upgrade's new roof) aren't undone.
    void made(const Key& key)
    {
        if (auto it = m_host.find(key); it != m_host.end())
        {
            it->second.tries = k_max_tries;
        }
    }
    std::size_t host_count() const { return m_host.size(); }

  private:
    struct Remote
    {
        Value value;
        int tries{};
    };

    static bool within(std::map<Key, double>& times, const Key& key, double now, double window)
    {
        std::erase_if(times, [&](const auto& t) { return now - t.second > window; });
        auto it = times.find(key);
        return it != times.end() && now - it->second <= window;
    }

    std::map<Key, Value> m_known;
    std::map<Key, double> m_touched;
    std::map<Key, double> m_applying;
    std::map<Key, Remote> m_host;
};

} // namespace gsscoop::core
