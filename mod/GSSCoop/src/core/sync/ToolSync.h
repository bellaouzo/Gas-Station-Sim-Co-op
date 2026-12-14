#pragma once
// Tools in players' hands (docs/systems/interaction.md, "Tools in hand"). Only how they look is shared:
// each player reports its tool's meshes, and the others show plain copies in its puppet's hand.
#include "core/protocol/ItemMessages.h"
#include "core/Types.h"
#include "StreamSettle.h"

#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace gsscoop::core
{

// A mesh at a world pose and scale, from the tool actor's root at tool.
ToolPart part_in_tool(const Pose& mesh, const Vec3& scale, const Pose& tool);
// The same tool showing the same meshes, wherever they sit.
bool same_meshes(const ToolCarryMsg& a, const ToolCarryMsg& b);
// The same tool and meshes, whatever they play: a copy can keep its parts and only change animation.
bool same_parts(const ToolCarryMsg& a, const ToolCarryMsg& b);

// The holder's side of ToolCarry: says when the local player's tool changes or its use starts or stops,
// and sends its parts again once the tool or a part moved enough (an animation, or the tool turning in
// view), at most every interval. The moves go out unreliable; once they stop the tool is sent once more.
class ToolReporter
{
  public:
    static constexpr double k_interval = 0.1;
    static constexpr float k_move_cm = 5.f;
    static constexpr float k_turn_deg = 8.f;

    std::optional<ToolCarryMsg> next(const ToolCarryMsg& state, double now);
    // The channel for the message next() just returned.
    Channel channel() const { return m_channel; }
    // The message next() just returned only moved the tool the others already have: pose_of() is enough.
    bool pose_only() const { return m_pose_only; }
    void reset();

  private:
    bool moved(const ToolCarryMsg& msg) const;

    ToolCarryMsg m_sent;
    double m_next{};
    StreamSettle m_stream;
    Channel m_channel{Channel::Reliable};
    bool m_pose_only{};
    std::uint32_t m_seq{}; // never reset: the other machines keep the last number they saw
};

// True when b differs from a in more than where the tool and its parts sit.
bool tool_event(const ToolCarryMsg& a, const ToolCarryMsg& b);

// The tool and what its meshes are and play, as a number: what same_meshes compares.
std::uint32_t tool_shape(const ToolCarryMsg& msg);
// The moving part of msg: its grip and where each part sits, with sender and seq.
ToolPoseMsg pose_of(const ToolCarryMsg& msg);
// Moves state to pose. False, and state unchanged, when pose belongs to another tool or other meshes.
bool apply_pose(ToolCarryMsg& state, const ToolPoseMsg& pose);

// The viewer's side of a tool's use: when its copy moves and how strongly, easing in and out. A press
// shorter than one send still plays a short round.
class ToolUseClock
{
  public:
    static constexpr double k_min_use = 0.6;
    static constexpr double k_ease_in = 0.15;
    static constexpr double k_ease_out = 0.25;

    struct Phase
    {
        float t{};      // seconds since the motion started
        float weight{}; // 0 to 1
    };

    // Each time the holder's ToolCarry arrives.
    void update(bool in_use, std::uint8_t uses, double now);
    // Empty while the copy is still.
    std::optional<Phase> at(double now);
    void reset() { *this = ToolUseClock{}; }

  private:
    bool m_seen{};
    std::uint8_t m_uses{};
    bool m_in_use{};
    double m_start{-1.0}; // the motion's start, -1 while still
    double m_until{};     // a press keeps it going until here
    double m_released{};
};

// Host: what tool each player holds now, for joiners.
class ToolBoard
{
  public:
    // A message with no tool clears the player's entry.
    void set(PlayerId player, const ToolCarryMsg& msg);
    void remove(PlayerId player) { m_holding.erase(player); }
    // Null when the player holds no tool.
    const ToolCarryMsg* find(PlayerId player) const;
    // apply_pose to the player's entry; false without one it fits.
    bool move(PlayerId player, const ToolPoseMsg& pose);
    // Each with sender set.
    std::vector<ToolCarryMsg> snapshot() const;
    void clear() { m_holding.clear(); }

  private:
    std::map<PlayerId, ToolCarryMsg> m_holding;
};

} // namespace gsscoop::core
