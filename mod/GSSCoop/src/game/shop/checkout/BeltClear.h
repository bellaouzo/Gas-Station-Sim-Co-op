#pragma once
// What stands in the way of a register's belt. The game only spawns a product where a box at one of
// the belt's spawn points finds nothing (FindSpawnTransformForItem), so a product left there stops
// every checkout at that register. Game thread only.
#include <cstdint>
#include <string>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class ItemShare;

struct SpawnPointReport
{
    std::string found; // every actor at the spawn points, for the log
    std::int32_t removed{};
};

// Lists the actors at the register's spawn points and destroys the loose products among them.
SpawnPointReport clear_spawn_points(RC::Unreal::UObject* station, const ItemShare& items);

// Destroys the spawned and bagged products a checkout left behind, as the game does when one ends,
// and empties those lists. Does nothing while a checkout runs. Returns how many were destroyed.
std::int32_t clear_leftovers(RC::Unreal::UObject* station);

} // namespace gsscoop::game
