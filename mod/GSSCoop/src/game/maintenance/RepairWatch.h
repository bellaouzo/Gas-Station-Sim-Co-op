#pragma once
// Other players' garage minigames (docs/systems/garage.md, "watching"). The player in a minigame streams
// its meshes against the car and the host relays them. Everyone else shows plain copies of those meshes at
// the car, hides the car meshes the minigame hides, names the repair under the player's name tag and turns
// its puppet to the part. Nothing here fixes a part; GarageShare does. Game thread only.
#include "core/Every.h"
#include "core/protocol/WatchMessages.h"
#include "core/sync/Interpolator.h"
#include "core/sync/RepairFeed.h"
#include "game/SyncSystem.h"
#include "ScratchDecals.h"

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <utility>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class GarageShare;
class PuppetManager;

class RepairWatch final : public SyncSystem
{
  public:
    RepairWatch(PuppetManager& puppets, GarageShare& garage) : m_puppets(puppets), m_garage(garage) {}

    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    // Removes every copy, shows the car meshes again and lets the puppets turn freely.
    void stop() override;
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_left(SyncContext& ctx, core::PlayerId id) override;
    void dump_state(std::vector<std::string>& out, double now) const override;

    std::string activity(core::PlayerId id) const { return m_running ? m_view.activity(id) : std::string{}; }

  private:
    struct Slot
    {
        core::ToolPart part;
        core::Interpolator motion{0.15, 0.25};
        RC::Unreal::FWeakObjectPtr actor;
        bool spawn_failed{};
    };
    struct Decal
    {
        core::RepairDecal decal;
        RC::Unreal::FWeakObjectPtr actor;
        float opacity{-1.f}; // as last set on the copy
        bool spawn_failed{};
    };
    struct Shown
    {
        std::map<std::uint8_t, Slot> slots;
        std::map<std::uint8_t, Decal> decals;
        std::vector<RC::Unreal::FWeakObjectPtr> hidden; // car meshes hidden here for this player
    };

    void on_shape(SyncContext& ctx, core::PlayerId from, const core::RepairShapeMsg& msg);
    void on_poses(SyncContext& ctx, core::PlayerId from, const core::RepairPosesMsg& msg);
    void read_mine(double now);
    void rebuild(core::PlayerId id);
    void rebuild_decals(Shown& shown, const std::vector<core::RepairDecal>& decals);
    void place_decals(RC::Unreal::UWorld* world, core::PlayerId id, Shown& shown, const core::Pose& frame);
    void remove(core::PlayerId id);
    void place(RC::Unreal::UWorld* world, double now);

    PuppetManager& m_puppets;
    GarageShare& m_garage;
    core::RepairFeed m_feed;
    repair::DecalSlots m_decal_slots;
    core::Every m_read{core::RepairFeed::k_interval};
    bool m_skip_logged{};
    std::pair<core::NetId, std::uint8_t> m_sending{core::k_no_entity, 0}; // the repair last logged as shared
    std::vector<core::RepairShapeMsg> m_out_shapes;
    std::vector<core::RepairPosesMsg> m_out_poses;

    core::RepairView m_view;
    std::map<core::PlayerId, Shown> m_shown;
    std::set<core::PlayerId> m_facing;
};

} // namespace gsscoop::game
