#pragma once
// Doors, levers and switches the host owns (docs/systems/world.md, "Doors, levers and switches"). The host
// sends each state when it changes; a client changes its own copy until it matches.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/ToggleMessages.h"

#include <compare>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace gsscoop::core
{

inline constexpr ActionId k_action_world_toggle = 30;

// Positions rounded to whole centimetres, so the host's floats and a client's match as keys.
struct ToggleKey
{
    std::uint8_t row{};
    std::int32_t x{}, y{}, z{};

    auto operator<=>(const ToggleKey&) const = default;
};

ToggleKey toggle_key(std::uint8_t row, const Vec3& pos);

// host
class ToggleBroadcast
{
  public:
    // true when the state is new or differs from the one last sent
    bool changed(const ToggleState& s);
    void reset() { m_sent.clear(); }

  private:
    std::map<ToggleKey, std::uint8_t> m_sent;
};

enum class ToggleStep : std::uint8_t
{
    Done,  // no target, or the local state matches it
    Wait,  // changed a moment ago; give it time to show
    Apply, // call the game's own function
    Write, // the function didn't change it: write the field
};

// client
class ToggleTargets
{
  public:
    static constexpr double k_settle = 3.0; // a door's timeline or a lever's montage
    static constexpr double k_retry = 10.0;

    void set(const ToggleState& s);
    std::vector<ToggleState> all() const;
    // can_write: the field may be written when the function doesn't change it.
    // latched: a set state is never cleared here (a lock that was opened stays open).
    ToggleStep step(const ToggleKey& key, std::uint8_t local, bool can_write, double now, bool latched = false);
    void reset() { m_targets.clear(); }
    std::size_t size() const { return m_targets.size(); }

  private:
    struct Target
    {
        ToggleState state;
        int attempts{};
        double next{};
    };
    std::map<ToggleKey, Target> m_targets;
};

struct ToggleClickArgs
{
    std::uint8_t row{};
    Vec3 pos;
    bool unlock{}; // the clicking player's key opened the lock in their game first
};

Bytes encode_toggle_click(const ToggleClickArgs& args);
std::optional<ToggleClickArgs> decode_toggle_click(std::span<const std::uint8_t> data);

} // namespace gsscoop::core
