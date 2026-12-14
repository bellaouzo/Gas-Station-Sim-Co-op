#include "ToolSync.h"

#include "core/Hash.h"
#include "ToolHold.h"

#include <algorithm>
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

bool same_parts(const ToolCarryMsg& a, const ToolCarryMsg& b)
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

bool same_meshes(const ToolCarryMsg& a, const ToolCarryMsg& b)
{
    if (!same_parts(a, b))
    {
        return false;
    }
    for (std::size_t i = 0; i < a.parts.size(); ++i)
    {
        if (a.parts[i].anim != b.parts[i].anim)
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

bool tool_event(const ToolCarryMsg& a, const ToolCarryMsg& b)
{
    return !same_meshes(a, b) || a.in_use != b.in_use || a.uses != b.uses;
}

std::uint32_t tool_shape(const ToolCarryMsg& msg)
{
    Fnv1a hash;
    hash.add(msg.tool_class).add_int(msg.parts.size());
    for (const ToolPart& part : msg.parts)
    {
        // the lengths keep "ab" + "c" apart from "a" + "bc"
        hash.add_int(part.mesh.size()).add(part.mesh).add_int(part.skeletal ? 1 : 0);
        hash.add_int(part.anim.size()).add(part.anim);
    }
    return hash.value32();
}

ToolPoseMsg pose_of(const ToolCarryMsg& msg)
{
    ToolPoseMsg pose{msg.sender, tool_shape(msg), msg.grip, {}, msg.seq};
    for (const ToolPart& part : msg.parts)
    {
        pose.parts.push_back(ToolPartPose{part.offset, part.rot});
    }
    return pose;
}

bool apply_pose(ToolCarryMsg& state, const ToolPoseMsg& pose)
{
    if (!state.holding() || state.parts.size() != pose.parts.size() || tool_shape(state) != pose.shape)
    {
        return false;
    }
    state.grip = pose.grip;
    for (std::size_t i = 0; i < pose.parts.size(); ++i)
    {
        state.parts[i].offset = pose.parts[i].offset;
        state.parts[i].rot = pose.parts[i].rot;
    }
    state.seq = pose.seq;
    return true;
}

std::optional<ToolCarryMsg> ToolReporter::next(const ToolCarryMsg& state, double now)
{
    ToolCarryMsg msg = state;
    msg.sender = k_no_player;
    msg.seq = 0;
    if (!msg.holding())
    {
        msg = ToolCarryMsg{};
    }
    m_pose_only = false;
    if (tool_event(msg, m_sent))
    {
        m_channel = m_stream.event();
    }
    else if (msg.holding() && now >= m_next && moved(msg))
    {
        m_channel = m_stream.moving(now);
        m_pose_only = true;
    }
    else if (m_stream.settled(now) && msg.holding())
    {
        m_channel = Channel::Reliable;
    }
    else
    {
        return std::nullopt;
    }
    m_sent = msg;
    m_next = now + k_interval;
    msg.seq = ++m_seq;
    return msg;
}

void ToolReporter::reset()
{
    m_sent = ToolCarryMsg{};
    m_next = 0.0;
    m_stream.reset();
    m_channel = Channel::Reliable;
    m_pose_only = false;
}

void ToolUseClock::update(bool in_use, std::uint8_t uses, double now)
{
    const bool pressed = (m_seen && uses != m_uses) || (in_use && !m_in_use);
    if (pressed)
    {
        if (m_start < 0.0)
        {
            m_start = now;
        }
        m_until = std::max(m_until, now + k_min_use);
    }
    if (m_in_use && !in_use)
    {
        m_released = now;
    }
    m_seen = true;
    m_uses = uses;
    m_in_use = in_use;
}

std::optional<ToolUseClock::Phase> ToolUseClock::at(double now)
{
    if (m_start < 0.0)
    {
        return std::nullopt;
    }
    const double t = now - m_start;
    double weight = std::clamp(t / k_ease_in, 0.0, 1.0);
    const double end = std::max(m_until, m_released);
    if (!m_in_use && now > end)
    {
        const double out = 1.0 - (now - end) / k_ease_out;
        if (out <= 0.0)
        {
            m_start = -1.0;
            return std::nullopt;
        }
        weight = std::min(weight, out);
    }
    return Phase{static_cast<float>(t), static_cast<float>(weight)};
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

const ToolCarryMsg* ToolBoard::find(PlayerId player) const
{
    const auto it = m_holding.find(player);
    return it == m_holding.end() ? nullptr : &it->second;
}

bool ToolBoard::move(PlayerId player, const ToolPoseMsg& pose)
{
    const auto it = m_holding.find(player);
    return it != m_holding.end() && apply_pose(it->second, pose);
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
