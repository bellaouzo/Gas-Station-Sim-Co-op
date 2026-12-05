#pragma once
// The worker pawns by net id, for field rows that target them (Target::Workers). Game thread only.
#include "core/Types.h"

#include <utility>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class WorkerLookup
{
  public:
    virtual ~WorkerLookup() = default;
    // every worker pawn that exists here, with its id
    virtual std::vector<std::pair<core::NetId, RC::Unreal::UObject*>> workers() const = 0;
    // the pawn for an id: the client's paired copy or its replica; null if there is none (yet)
    virtual RC::Unreal::UObject* worker(core::NetId id) const = 0;
};

} // namespace gsscoop::game
