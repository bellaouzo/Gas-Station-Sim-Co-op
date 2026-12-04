#include "ToolSync.h"

#include "ToolHold.h"

#include <cmath>

namespace gsscoop::core
{
namespace
{

float wrap_degrees(float deg)
{
    deg = std::fmod(deg, 360.f);
    return deg > 180.f ? deg - 360.f : deg < -180.f ? deg + 360.f : deg;
}

float angle_between(float a, float b)
{
    return std::abs(wrap_degrees(a - b));
}

bool turned(const Rot3& a, const Rot3& b, float deg)
{
    return angle_between(a.pitch, b.pitch) >= deg || angle_between(a.yaw, b.yaw) >= deg ||
           angle_between(a.roll, b.roll) >= deg;
}

} // namespace

bool same_meshes(const ToolCarryMsg& a, const ToolCarryMsg& b)
{
    if (a.tool_class != b.tool_class || a.parts.size() != b.parts.size())
    {
        return false;
    }
    for (std::size_t i = 0; i < a.parts.size(); ++i)
    {
        if (a.parts[i].mesh != b.parts[i].mesh || a.parts[i].skeletal != b.parts[i].skeletal ||
            a.parts[i].anim != b.parts[i].anim)
        {
            return false;
        }
    }
    return true;
}

ToolPart part_in_tool(const Pose& mesh, const Vec3& scale, const Pose& tool)
{
    ToolPart part;
    part.offset = unrotate(tool.rot, {mesh.pos.x - tool.pos.x, mesh.pos.y - tool.pos.y, mesh.pos.z - tool.pos.z});
    const Rot3 rot = relative(tool.rot, mesh.rot);
    part.rot = {wrap_degrees(rot.pitch), wrap_degrees(rot.yaw), wrap_degrees(rot.roll)};
    part.scale = scale;
    return part;
}

bool ToolReporter::moved(const ToolCarryMsg& msg) const
{
    if (turned(msg.grip, m_sent.grip, k_turn_deg))
    {
        return true;
    }
    for (std::size_t i = 0; i < msg.parts.size(); ++i)
    {
        const ToolPart& a = msg.parts[i];
        const ToolPart& b = m_sent.parts[i];
        const float dx = a.offset.x - b.offset.x;
        const float dy = a.offset.y - b.offset.y;
        const float dz = a.offset.z - b.offset.z;
        if (dx * dx + dy * dy + dz * dz >= k_move_cm * k_move_cm || turned(a.rot, b.rot, k_turn_deg))
        {
            return true;
        }
    }
    return false;
}

std::optional<ToolCarryMsg> ToolReporter::next(const ToolCarryMsg& state, double now)
{
    ToolCarryMsg msg = state;
    msg.sender = k_no_player;
    if (!msg.holding())
    {
        msg = ToolCarryMsg{};
    }
    bool due = !same_meshes(msg, m_sent);
    if (!due && msg.holding() && now >= m_next)
    {
        due = moved(msg);
    }
    if (!due)
    {
        return std::nullopt;
    }
    m_sent = msg;
    m_next = now + k_interval;
    return msg;
}

void ToolReporter::reset()
{
    m_sent = ToolCarryMsg{};
    m_next = 0.0;
}

void ToolBoard::set(PlayerId player, const ToolCarryMsg& msg)
{
    if (player == k_no_player)
    {
        return;
    }
    if (!msg.holding())
    {
        m_holding.erase(player);
        return;
    }
    ToolCarryMsg& entry = m_holding[player];
    entry = msg;
    entry.sender = player;
}

std::vector<ToolCarryMsg> ToolBoard::snapshot() const
{
    std::vector<ToolCarryMsg> out;
    for (const auto& [player, msg] : m_holding)
    {
        out.push_back(msg);
    }
    return out;
}

} // namespace gsscoop::core
