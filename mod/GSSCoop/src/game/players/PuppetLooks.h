#pragma once
// Game thread only. Finds the characters remote players are shown as: classes the game's AI manager
// never spawns as an NPC, so a player can't be mistaken for a customer.
#include "core/Types.h"
#include "game/mirror/MirrorTargets.h"

#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace gsscoop::game
{

class ReplicaSpawner;

class PuppetLooks
{
  public:
    // The class path for this player, or empty while the game's AI manager isn't there yet.
    std::string for_player(core::PlayerId id, ReplicaSpawner& spawner, double now);
    // The class path of a chosen character (core::k_bodies), or empty if it didn't load, an NPC is spawned
    // as it, or the AI manager isn't there yet.
    std::string chosen(std::uint8_t body, ReplicaSpawner& spawner, double now);
    // The class names (no path) of the looks no NPC has, so any such character in the world is a player's.
    // Empty while the AI manager isn't there yet.
    std::vector<std::string> player_only_classes(ReplicaSpawner& spawner, double now);
    // Starts loading the looks in the background, so the first puppet doesn't wait for them.
    void warm(ReplicaSpawner& spawner, double now)
    {
        if (!m_ready)
        {
            resolve(spawner, now);
        }
    }
    void clear();

  private:
    bool resolve(ReplicaSpawner& spawner, double now);

    bool m_ready{};
    std::vector<std::string> m_usable;
    std::set<std::string, std::less<>> m_npc_classes;
    SingletonCache m_singletons;
};

} // namespace gsscoop::game
