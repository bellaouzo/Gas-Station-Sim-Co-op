#pragma once
// This player's garage minigame as the other players get it (docs/systems/garage.md, "watching"): what it
// shows turned into RepairShape and RepairPoses messages.
#include "core/protocol/WatchMessages.h"
#include "core/Types.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::core
{

// One reading of the minigame running here. Meshes are the visible ones, each at its slot.
struct RepairReading
{
    NetId vehicle{k_no_entity};
    std::uint8_t part{};
    std::uint8_t kind{};
    std::vector<RepairMesh> meshes;
    std::vector<HiddenPart> hidden;
    std::vector<RepairDecal> decals;
};

class RepairFeed
{
  public:
    static constexpr double k_interval = 0.1;
    static constexpr double k_resend = 5.0; // the whole shape again, for players who joined since
    static constexpr double k_pose_refresh = 1.0;
    static constexpr float k_move = 0.2f;      // cm
    static constexpr float k_turn = 0.5f;      // degrees
    static constexpr float k_fade_step = 0.1f; // a scratch's opacity is sent again when it moves this much

    void clear();
    // A reading every k_interval; nullopt while no minigame runs here.
    void read(const std::optional<RepairReading>& reading, double now);
    std::vector<RepairShapeMsg> take_shapes();
    std::optional<RepairPosesMsg> take_poses();
    bool active() const { return m_sent.has_value(); }
    const std::optional<RepairReading>& sent() const { return m_sent; }

  private:
    struct SentPose
    {
        Vec3 offset;
        Rot3 rot;
        double at{};
    };

    void send_shape(const RepairReading& reading, double now);
    static bool moved(const SentPose& sent, const ToolPart& now);

    std::optional<RepairReading> m_sent;
    std::map<std::uint8_t, SentPose> m_poses;
    std::vector<RepairShapeMsg> m_shapes_out;
    std::optional<RepairPosesMsg> m_poses_out;
    double m_shape_at{};
    std::uint32_t m_seq{};
};

// Other players' minigames as this machine shows them.
class RepairView
{
  public:
    static constexpr double k_quiet_for = 8.0; // a minigame not heard from for this long has ended

    struct Watched
    {
        RepairReading shape;
        double heard{};
    };

    void clear() { m_players.clear(); }
    // True if the player's meshes or hidden parts changed, so its copies must be rebuilt.
    bool on_shape(PlayerId from, const RepairShapeMsg& msg, double now);
    // The poses of a minigame being watched; empty if it isn't.
    std::vector<RepairMeshPose> on_poses(PlayerId from, const RepairPosesMsg& msg, double now);
    // The players whose minigame went quiet, now dropped.
    std::vector<PlayerId> expire(double now);
    bool drop(PlayerId id) { return m_players.erase(id) > 0; }
    const Watched* player(PlayerId id) const;
    const std::map<PlayerId, Watched>& players() const { return m_players; }
    // The line under the player's name tag; empty while it isn't repairing.
    std::string activity(PlayerId id) const;

  private:
    std::map<PlayerId, Watched> m_players;
};

// Whether two readings show the same meshes on the same part, ignoring where the meshes are, and the same
// scratches to within k_fade_step of opacity.
bool same_repair_shape(const RepairReading& a, const RepairReading& b);
// "a wheel", "a mirror", ... for EGarageMinigame.
std::string repair_kind_text(std::uint8_t kind);

} // namespace gsscoop::core
