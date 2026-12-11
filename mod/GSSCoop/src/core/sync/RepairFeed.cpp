#include "RepairFeed.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{
namespace
{

bool same_mesh(const RepairMesh& a, const RepairMesh& b)
{
    const auto near = [](float x, float y) { return std::fabs(x - y) < 0.001f; };
    return a.slot == b.slot && a.part.mesh == b.part.mesh && a.part.skeletal == b.part.skeletal &&
           a.part.anim == b.part.anim && near(a.part.scale.x, b.part.scale.x) && near(a.part.scale.y, b.part.scale.y) &&
           near(a.part.scale.z, b.part.scale.z);
}

bool same_decal(const RepairDecal& a, const RepairDecal& b)
{
    const auto near = [](const Vec3& x, const Vec3& y) {
        return std::fabs(x.x - y.x) < 0.5f && std::fabs(x.y - y.y) < 0.5f && std::fabs(x.z - y.z) < 0.5f;
    };
    return a.slot == b.slot && a.material == b.material && near(a.offset, b.offset) && near(a.size, b.size) &&
           std::fabs(a.opacity - b.opacity) < RepairFeed::k_fade_step;
}

float turn(float a, float b)
{
    float d = std::fmod(std::fabs(a - b), 360.f);
    return d > 180.f ? 360.f - d : d;
}

} // namespace

bool RepairFeed::moved(const SentPose& sent, const ToolPart& now)
{
    const float dx = now.offset.x - sent.offset.x;
    const float dy = now.offset.y - sent.offset.y;
    const float dz = now.offset.z - sent.offset.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz) > RepairFeed::k_move ||
           turn(now.rot.pitch, sent.rot.pitch) > RepairFeed::k_turn ||
           turn(now.rot.yaw, sent.rot.yaw) > RepairFeed::k_turn ||
           turn(now.rot.roll, sent.rot.roll) > RepairFeed::k_turn;
}

bool same_repair_shape(const RepairReading& a, const RepairReading& b)
{
    return a.vehicle == b.vehicle && a.part == b.part && a.kind == b.kind && a.hidden == b.hidden &&
           std::equal(a.meshes.begin(), a.meshes.end(), b.meshes.begin(), b.meshes.end(), same_mesh) &&
           std::equal(a.decals.begin(), a.decals.end(), b.decals.begin(), b.decals.end(), same_decal);
}

std::string repair_kind_text(std::uint8_t kind)
{
    switch (kind)
    {
    case 0:
        return "a wheel";
    case 1:
        return "a mirror";
    case 2:
        return "scratches";
    case 3:
        return "the oil";
    case 4:
        return "the battery";
    case 5:
        return "the coolant";
    case 6:
        return "the spark plugs";
    default:
        return "a part";
    }
}

void RepairFeed::clear()
{
    m_sent.reset();
    m_poses.clear();
    m_shapes_out.clear();
    m_poses_out.reset();
    m_shape_at = 0.0;
}

void RepairFeed::send_shape(const RepairReading& reading, double now)
{
    m_shapes_out.push_back(RepairShapeMsg{k_no_player, reading.vehicle, reading.part, reading.kind, true,
                                          reading.meshes, reading.hidden, reading.decals});
    m_sent = reading;
    m_shape_at = now;
    m_poses.clear();
    for (const auto& mesh : reading.meshes)
    {
        m_poses[mesh.slot] = SentPose{mesh.part.offset, mesh.part.rot, now};
    }
}

void RepairFeed::read(const std::optional<RepairReading>& reading, double now)
{
    if (!reading)
    {
        if (m_sent)
        {
            m_shapes_out.push_back(RepairShapeMsg{k_no_player, m_sent->vehicle, m_sent->part, m_sent->kind, false});
            m_sent.reset();
            m_poses.clear();
        }
        return;
    }
    if (!m_sent || !same_repair_shape(*m_sent, *reading) || now - m_shape_at >= k_resend)
    {
        if (m_sent && (m_sent->vehicle != reading->vehicle || m_sent->part != reading->part))
        {
            // A new part: the old one ends first, so watchers drop its meshes.
            m_shapes_out.push_back(RepairShapeMsg{k_no_player, m_sent->vehicle, m_sent->part, m_sent->kind, false});
        }
        send_shape(*reading, now);
        return;
    }
    std::vector<RepairMeshPose> poses;
    for (const auto& mesh : reading->meshes)
    {
        SentPose& sent = m_poses[mesh.slot];
        if (moved(sent, mesh.part) || now - sent.at >= k_pose_refresh)
        {
            sent = SentPose{mesh.part.offset, mesh.part.rot, now};
            poses.push_back(RepairMeshPose{mesh.slot, mesh.part.offset, mesh.part.rot});
        }
    }
    if (!poses.empty())
    {
        m_poses_out = RepairPosesMsg{k_no_player, reading->vehicle, ++m_seq, now, std::move(poses)};
    }
}

std::vector<RepairShapeMsg> RepairFeed::take_shapes()
{
    auto out = std::move(m_shapes_out);
    m_shapes_out.clear();
    return out;
}

std::optional<RepairPosesMsg> RepairFeed::take_poses()
{
    auto out = std::move(m_poses_out);
    m_poses_out.reset();
    return out;
}

bool RepairView::on_shape(PlayerId from, const RepairShapeMsg& msg, double now)
{
    auto it = m_players.find(from);
    if (!msg.active)
    {
        // An end for another part than the one shown is stale.
        if (it == m_players.end() || it->second.shape.vehicle != msg.vehicle || it->second.shape.part != msg.part)
        {
            return false;
        }
        m_players.erase(it);
        return true;
    }
    RepairReading shape{msg.vehicle, msg.part, msg.kind, msg.meshes, msg.hidden, msg.decals};
    const bool changed = it == m_players.end() || !same_repair_shape(it->second.shape, shape);
    m_players[from] = Watched{std::move(shape), now};
    return changed;
}

std::vector<RepairMeshPose> RepairView::on_poses(PlayerId from, const RepairPosesMsg& msg, double now)
{
    auto it = m_players.find(from);
    if (it == m_players.end() || it->second.shape.vehicle != msg.vehicle)
    {
        return {};
    }
    it->second.heard = now;
    std::vector<RepairMeshPose> out;
    for (const auto& pose : msg.poses)
    {
        auto& meshes = it->second.shape.meshes;
        auto mesh =
            std::find_if(meshes.begin(), meshes.end(), [&](const RepairMesh& m) { return m.slot == pose.slot; });
        if (mesh != meshes.end())
        {
            mesh->part.offset = pose.offset;
            mesh->part.rot = pose.rot;
            out.push_back(pose);
        }
    }
    return out;
}

std::vector<PlayerId> RepairView::expire(double now)
{
    std::vector<PlayerId> out;
    for (auto it = m_players.begin(); it != m_players.end();)
    {
        if (now - it->second.heard > k_quiet_for)
        {
            out.push_back(it->first);
            it = m_players.erase(it);
        }
        else
        {
            ++it;
        }
    }
    return out;
}

const RepairView::Watched* RepairView::player(PlayerId id) const
{
    auto it = m_players.find(id);
    return it == m_players.end() ? nullptr : &it->second;
}

std::string RepairView::activity(PlayerId id) const
{
    const Watched* watched = player(id);
    return watched ? "Repairing " + repair_kind_text(watched->shape.kind) : std::string{};
}

} // namespace gsscoop::core
