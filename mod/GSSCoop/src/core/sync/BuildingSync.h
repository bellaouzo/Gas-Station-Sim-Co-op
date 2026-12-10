#pragma once
// Building levels, bought maps and purchase sublevels (docs/systems/building.md, "Implemented"). The host
// reports changes; a client follows them and reports purchases its own game made without asking first.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/BuildingMessages.h"

#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

// The host pays for a tech tree level and raises the building. Args: the technology asset's path.
inline constexpr ActionId k_action_upgrade = 10;
// The client's game already paid and raised the building (the entity). Args: the new level.
inline constexpr ActionId k_action_building_bought = 11;
// The client's game already paid for a map. Args: the map name.
inline constexpr ActionId k_action_map_bought = 12;

Bytes encode_name_arg(std::string_view name);
// Not empty, nothing after it.
std::optional<std::string> decode_name_arg(std::span<const std::uint8_t> data);
Bytes encode_level_arg(std::int32_t level);
// 1 to k_max_building_level.
std::optional<std::int32_t> decode_level_arg(std::span<const std::uint8_t> data);

// Host: the level last seen per building.
class BuildingLevels
{
  public:
    enum class Seen
    {
        Same,
        First,
        Changed,
    };

    Seen observe(NetId building, std::int32_t level);
    std::vector<BuildingLevelMsg> snapshot() const;
    void clear() { m_levels.clear(); }

  private:
    std::map<NetId, std::int32_t> m_levels;
};

enum class LevelStep
{
    None,    // already there
    Upgrade, // one level up, as the host's game did it
    Load,    // a jump, or a joiner catching up: the save-load path
    Ahead,   // the local game is past the host; left alone
};

// What a client does with a host level, given its own.
LevelStep level_step(std::int32_t local, const BuildingLevelMsg& msg);

// Client: what the host said per building, and which local rises are the client's own purchases.
class BuildingFollower
{
  public:
    // Kept until take_ready() hands it out; the newest per building wins.
    void on_host(const BuildingLevelMsg& msg);
    // Messages for buildings that are found locally now; resolved(building) answers that.
    template <class Resolved> std::vector<BuildingLevelMsg> take_ready(Resolved resolved)
    {
        std::vector<BuildingLevelMsg> out;
        for (auto it = m_waiting.begin(); it != m_waiting.end();)
        {
            if (resolved(it->first))
            {
                out.push_back(it->second);
                it = m_waiting.erase(it);
            }
            else
            {
                ++it;
            }
        }
        return out;
    }
    std::size_t waiting() const { return m_waiting.size(); }

    // The local level as read now. Returns a level to report when the local game raised the building past
    // both its first reading and the host's level; each level is reported once.
    std::optional<std::int32_t> local(NetId building, std::int32_t level);
    void clear();

  private:
    std::map<NetId, BuildingLevelMsg> m_waiting;
    std::map<NetId, std::int32_t> m_host;
    std::map<NetId, std::int32_t> m_baseline;
    std::map<NetId, std::int32_t> m_reported;
};

// Host: names already sent. The first reading is the baseline joiners get as a snapshot.
class NameSet
{
  public:
    // Names in current that weren't there before, in order. The first call returns nothing.
    std::vector<std::string> added(const std::vector<std::string>& current);
    bool seeded() const { return m_seeded; }
    bool contains(const std::string& name) const { return m_names.contains(name); }
    void insert(const std::string& name) { m_names.insert(name); }
    const std::set<std::string>& all() const { return m_names; }
    void clear();

  private:
    std::set<std::string> m_names;
    bool m_seeded{};
};

// Client: which local map names are the client's own purchases the host doesn't know about.
class MapFollower
{
  public:
    void on_host(const std::string& map) { m_host.insert(map); }
    bool host_has(const std::string& map) const { return m_host.contains(map); }
    // The local names as read now. The first reading is the baseline (the host's save); later names the
    // host never sent are returned once each.
    std::vector<std::string> local(const std::vector<std::string>& names);
    void clear();

  private:
    std::set<std::string> m_host;
    std::set<std::string> m_baseline;
    std::set<std::string> m_reported;
    bool m_seeded{};
};

struct StreamState
{
    bool loaded{};
    bool visible{};

    bool operator==(const StreamState&) const = default;
};

// Host: the purchase sublevels and the state clients last got. A change is sent only while a window
// opened by a purchase is open, so a sublevel the game shows or hides for one player (a preview) stays
// on that machine.
class LevelTracker
{
  public:
    static constexpr double k_window = 30.0;

    // Names are tracked from then on, for the rest of the session.
    void track(const std::vector<std::string>& names);
    const std::set<std::string>& tracked() const { return m_tracked; }
    void open_window(double now) { m_window_until = now + k_window; }
    bool window_open(double now) const { return now < m_window_until; }

    // The state as read now; returns the message to broadcast, if any. The first reading of a name
    // outside the window is the baseline.
    std::optional<LevelStateMsg> observe(const std::string& name, StreamState state, double now);
    void clear();

  private:
    std::set<std::string> m_tracked;
    std::map<std::string, StreamState> m_sent;
    double m_window_until{-1.0};
};

// The short package name of a level: "/Game/Maps/Sublevels/Garage_lvl1" and "Garage_lvl1" both give
// "Garage_lvl1". Compared without case, as the engine does.
std::string short_level_name(std::string_view package);
bool same_level(std::string_view a, std::string_view b);

} // namespace gsscoop::core
