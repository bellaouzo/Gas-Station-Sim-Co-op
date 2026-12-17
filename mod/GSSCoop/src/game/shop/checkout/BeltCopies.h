#pragma once
// The products on another player's register counter as this machine shows them: spawned from their
// class, no physics, no collision and nothing to interact with, moved along the sender's pose stream.
// They never touch this machine's register, basket or stock. Game thread only.
#include "core/protocol/WatchMessages.h"
#include "core/sync/CheckoutView.h"
#include "core/sync/Interpolator.h"
#include "game/engine/ReplicaSpawn.h"

#include <cstdint>
#include <map>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <utility>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class BeltCopies
{
  public:
    void apply(const core::BeltChange& change);
    void push(core::PlayerId player, const core::BeltItemPose& pose, std::uint32_t seq, double time, double now);
    // Spawns the copies that have a pose and moves every copy to its interpolated pose.
    void update(RC::Unreal::UWorld* world, double now);
    // Destroys every copy.
    void clear();
    std::size_t size() const { return m_copies.size(); }

  private:
    using Key = std::pair<core::PlayerId, std::uint16_t>;

    struct Copy
    {
        std::string product;
        float scale{1.f};
        core::Interpolator motion{0.15, 0.25};
        RC::Unreal::FWeakObjectPtr actor;
        ActorPlacement placement;
        std::uint8_t flags{};
        bool spawn_failed{};
        bool hidden{};
    };

    RC::Unreal::UObject* spawn(RC::Unreal::UWorld* world, Copy& copy, const core::Pose& pose);
    void remove(const Key& key);

    std::map<Key, Copy> m_copies;
    ReplicaSpawner m_spawner;
};

} // namespace gsscoop::game
