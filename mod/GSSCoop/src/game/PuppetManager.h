#pragma once
// game thread only. puppets are held weakly so a map change just respawns them.
// A puppet is a customer character spawned without AI, animated from its speed. If that class can't
// be loaded it falls back to a cube.
#include "ReplicaSpawn.h"
#include "core/Interpolator.h"
#include "core/Protocol.h"
#include "core/Types.h"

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

class PuppetManager
{
  public:
    void add(const core::PlayerInfo& player);
    void remove(core::PlayerId id);
    void push(const core::PlayerTransform& transform, double now);

    // Spawns missing puppets, then moves each one to its interpolated pose. local_pawn is only used
    // to put the puppet's feet where the remote player's capsule stands.
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* local_pawn, double now);

    // destroys the actors too
    void clear();

    std::size_t size() const { return m_puppets.size(); }

  private:
    struct Puppet
    {
        std::string name;
        core::Interpolator interp;
        RC::Unreal::FWeakObjectPtr actor;
        double next_spawn_attempt{};
        bool character{};      // false for the cube
        float half_height{};   // the puppet's capsule, 0 for the cube
        core::Vec3 last_pos;
        double last_time{-1.0};
    };

    RC::Unreal::UObject* spawn(RC::Unreal::UWorld* world, core::PlayerId id, Puppet& p, const core::Pose& pose);
    RC::Unreal::UObject* spawn_character(RC::Unreal::UWorld* world, core::PlayerId id, Puppet& p,
                                         const core::Pose& pose);
    RC::Unreal::UObject* spawn_cube(RC::Unreal::UWorld* world, const core::Pose& pose);
    void animate(RC::Unreal::UObject* actor, Puppet& p, const core::Pose& pose, double now);

    std::map<core::PlayerId, Puppet> m_puppets;
    ReplicaSpawner m_spawner;
    RC::Unreal::UObject* m_cube_class{};
    RC::Unreal::UObject* m_cube_mesh{};
    bool m_cube_resolved{};
};

} // namespace gsscoop::game
