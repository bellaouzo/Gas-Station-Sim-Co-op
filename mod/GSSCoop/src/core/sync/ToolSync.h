#pragma once
// Tools in players' hands (docs/systems/interaction.md, "Tools in hand"). Only how they look is shared:
// each player reports its tool's meshes, and the others show plain copies in its puppet's hand.
#include "core/protocol/Protocol.h"
#include "core/Types.h"

#include <map>
#include <optional>
#include <vector>

namespace gsscoop::core
{

// A mesh at a world pose and scale, from the tool actor's root at tool.
ToolPart part_in_tool(const Pose& mesh, const Vec3& scale, const Pose& tool);
// The same tool showing the same meshes, wherever they sit.
bool same_meshes(const ToolCarryMsg& a, const ToolCarryMsg& b);

// The holder's side of ToolCarry: says when the local player's tool changes, and sends its parts again
// once the tool or a part moved enough (an animation, or the tool turning in view), at most every interval.
class ToolReporter
{
  public:
    static constexpr double k_interval = 0.1;
    static constexpr float k_move_cm = 5.f;
    static constexpr float k_turn_deg = 8.f;

    std::optional<ToolCarryMsg> next(const ToolCarryMsg& state, double now);
    void reset();

  private:
    bool moved(const ToolCarryMsg& msg) const;

    ToolCarryMsg m_sent;
    double m_next{};
};

// Host: what tool each player holds now, for joiners.
class ToolBoard
{
  public:
    // A message with no tool clears the player's entry.
    void set(PlayerId player, const ToolCarryMsg& msg);
    void remove(PlayerId player) { m_holding.erase(player); }
    // Each with sender set.
    std::vector<ToolCarryMsg> snapshot() const;
    void clear() { m_holding.clear(); }

  private:
    std::map<PlayerId, ToolCarryMsg> m_holding;
};

} // namespace gsscoop::core
