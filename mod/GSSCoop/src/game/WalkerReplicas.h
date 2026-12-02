#pragma once
// Client copies of the host's customers on foot: spawned from CustomerSpawn without AI, moved from
// AiTransforms with the velocity their animation Blueprint reads, hidden while the host hides them,
// and given the host's one-off animations (CustomerAnim). Game thread only.
#include "ReplicaSpawn.h"
#include "core/Interpolator.h"
#include "core/Protocol.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <map>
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
    void update(RC::Unreal::UWorld* world, double now);
    void play(const core::CustomerAnimMsg& anim);
    void clear();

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
        core::Vec3 last_pos;
        double last_time{-1.0};
    };

    RC::Unreal::UObject* spawn(RC::Unreal::UWorld* world, core::NetId id, Walker& walker, const core::Pose& pose);
    void move(RC::Unreal::UObject* actor, Walker& walker, const core::Pose& pose, double now);

    std::map<core::NetId, Walker> m_walkers;
    ReplicaSpawner m_spawner;
};

} // namespace gsscoop::game
