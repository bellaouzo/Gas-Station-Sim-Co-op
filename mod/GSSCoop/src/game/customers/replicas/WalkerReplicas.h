#pragma once
// Client copies of the host's customers on foot: spawned from CustomerSpawn without AI, moved from
// AiTransforms with the velocity their animation Blueprint reads, seated in the replica car while the
// host's customer sits in its car, and given the host's montages and one-off animations. Game thread only.
#include "CarReplicas.h"
#include "CustomerAnimState.h"
#include "game/engine/ReplicaSpawn.h"
#include "core/sync/Interpolator.h"
#include "core/protocol/Protocol.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <cstdint>
#include <map>
#include <set>
#include <string>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class WalkerReplicas
{
  public:
    void add(const core::CustomerSpawnMsg& spawn);
    void remove(core::NetId id);
    void push(const core::AiTransformsMsg& msg, double now);
    // Spawns at most spawn_budget missing replicas and takes what it used off it.
    void update(RC::Unreal::UWorld* world, double now, const CarReplicas& cars, int& spawn_budget);
    void play(const core::CustomerAnimMsg& anim);
    void play_montage(const core::CustomerMontageMsg& msg);
    void clear();

    RC::Unreal::UObject* actor(core::NetId id) const;
    core::NetId id_of(RC::Unreal::UObject* actor) const;

  private:
    struct Walker
    {
        std::string character_class;
        core::Pose start;
        core::Interpolator interp;
        RC::Unreal::FWeakObjectPtr actor;
        double next_spawn{};
        bool hidden{};          // what the host says
        bool hidden_shown{};    // what the replica shows
        core::NetId vehicle{core::k_no_entity};
        bool in_car{};                      // what the host says
        std::uint8_t anim_flags{};          // k_pose_anim_* from the host
        std::uint8_t movement_type{};       // EMovementType from the host
        RC::Unreal::FWeakObjectPtr seated;  // the replica car it is attached to
        core::Vec3 last_pos;
        double last_time{-1.0};
        AnimStateWriter anim;
        ActorPlacement placement;
        RC::Unreal::FWeakObjectPtr movement;  // CharacterMovement, which holds velocity
        core::Vec3* velocity{};
        bool still{};  // velocity is zero and the pose hasn't changed since
    };

    RC::Unreal::UObject* spawn(RC::Unreal::UWorld* world, core::NetId id, Walker& walker, const core::Pose& pose);
    void set_velocity(Walker& walker, const core::Pose& pose, double now, bool moved);
    void move(RC::Unreal::UObject* actor, Walker& walker, const core::Pose& pose, double now, RC::Unreal::UObject* car);

    std::map<core::NetId, Walker> m_walkers;
    ReplicaSpawner m_spawner;
    std::set<std::string> m_missing_montages;
};

} // namespace gsscoop::game
