#pragma once
// Remote players as puppet actors (milestone 1: a scaled cube). Game thread only.
// Puppets are held weakly: when a map change destroys them they are simply respawned.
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

    // Spawn missing puppets into world and move all of them to their interpolated pose.
    void update(RC::Unreal::UWorld* world, double now);

    // Destroy every puppet actor and forget all players (session ended).
    void clear();

    std::size_t size() const { return m_puppets.size(); }

  private:
    struct Puppet
    {
        std::string name;
        core::Interpolator interp;
        RC::Unreal::FWeakObjectPtr actor;
        double next_spawn_attempt{};
    };

    bool resolve_assets();
    RC::Unreal::UObject* spawn(RC::Unreal::UWorld* world, const core::Pose& pose, const std::string& name);

    std::map<core::PlayerId, Puppet> m_puppets;
    RC::Unreal::UObject* m_actor_class{};
    RC::Unreal::UObject* m_mesh{};
    bool m_assets_resolved{};
    bool m_assets_logged{};
};

} // namespace gsscoop::game
