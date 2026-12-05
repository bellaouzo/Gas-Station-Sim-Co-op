#pragma once
// Matches the host's workers with the copies a joined client's save already put in its world, so a
// worker is never there twice (docs/systems/workers.md).
#include "core/protocol/WorkerMessages.h"
#include "EntityTable.h"

#include <string>
#include <vector>

namespace gsscoop::core
{

struct WorkerWant
{
    NetId id{k_no_entity};
    std::string pawn_class;
    std::string name;
    std::uint8_t index{k_no_roster_index};
    Vec3 pos;
};

struct WorkerHave
{
    EntityHandle handle{};
    std::string pawn_class;
    std::string name;
    std::uint8_t index{k_no_roster_index};
    Vec3 pos;
};

struct WorkerPair
{
    NetId id{k_no_entity};
    EntityHandle handle{};
};

// Same class only. Among candidates a matching name wins, then a matching roster index, then the
// nearest. Each worker and each copy is used at most once.
std::vector<WorkerPair> pair_workers(const std::vector<WorkerWant>& wants, const std::vector<WorkerHave>& haves);

} // namespace gsscoop::core
