#pragma once
// The host's customers by net id, for call rows that target them (Target::Customers). Game thread only.
#include "core/Types.h"

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class CustomerLookup
{
  public:
    virtual ~CustomerLookup() = default;
    // host: the id clients know this pawn by; k_no_entity if it isn't a shared customer
    virtual core::NetId customer_id(RC::Unreal::UObject* pawn) const = 0;
    // client: the replica of the host's customer; null if there is none (yet)
    virtual RC::Unreal::UObject* replica(core::NetId id) const = 0;
};

} // namespace gsscoop::game
