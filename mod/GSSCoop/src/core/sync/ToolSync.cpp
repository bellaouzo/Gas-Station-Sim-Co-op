#include "ToolSync.h"

#include <cmath>

namespace gsscoop::core
{
namespace
{

constexpr float k_deg = 3.14159265f / 180.f;

float wrap_degrees(float deg)
{
    deg = std::fmod(deg, 360.f);
    return deg > 180.f ? deg - 360.f : deg < -180.f ? deg + 360.f : deg;
}

float angle_between(float a, float b)
{
    return std::abs(wrap_degrees(a - b));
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
        if (a.parts[i].mesh != b.parts[i].mesh || a.parts[i].skeletal != b.parts[i].skeletal)
        {
            return false;
        }
    }
    return true;
}

ToolPart part_in_facing(const Pose& mesh, const Vec3& scale, const Pose& pawn)
{
    const float c = std::cos(pawn.rot.yaw * k_deg);
    const float s = std::sin(pawn.rot.yaw * k_deg);
    const float dx = mesh.pos.x - pawn.pos.x;
    const float dy = mesh.pos.y - pawn.pos.y;
    ToolPart part;
    part.offset = {dx * c + dy * s, dy * c - dx * s, mesh.pos.z - pawn.pos.z};
    // The pawn only turns about z, and a rotator applies yaw last, so only the yaw is relative.
    part.rot = {wrap_degrees(mesh.rot.pitch), wrap_degrees(mesh.rot.yaw - pawn.rot.yaw), wrap_degrees(mesh.rot.roll)};
    part.scale = scale;
    return part;
}

bool ToolReporter::moved(const ToolCarryMsg& msg) const
{
    for (std::size_t i = 0; i < msg.parts.size(); ++i)
    {
        const ToolPart& a = msg.parts[i];
        const ToolPart& b = m_sent.parts[i];
        const float dx = a.offset.x - b.offset.x;
        const float dy = a.offset.y - b.offset.y;
        const float dz = a.offset.z - b.offset.z;
        if (dx * dx + dy * dy + dz * dz >= k_move_cm * k_move_cm ||
            angle_between(a.rot.pitch, b.rot.pitch) >= k_turn_deg ||
            angle_between(a.rot.yaw, b.rot.yaw) >= k_turn_deg || angle_between(a.rot.roll, b.rot.roll) >= k_turn_deg)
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
