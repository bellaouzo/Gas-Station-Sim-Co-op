#pragma once
// Host: reads what a customer pawn is doing (AAICharacterBase.CurrentActiveTask and TargetActor).
// Game thread only.
#include "core/protocol/CustomerMessages.h"

#include <string>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class EntityRegistry;

// The task is "None" between tasks. The target is k_no_entity unless it is a shared station.
core::CustomerTaskMsg read_task(RC::Unreal::UObject* pawn, core::NetId id, const EntityRegistry& entities);

// The target actor's object name, for the log when it isn't an entity.
std::string target_name(RC::Unreal::UObject* pawn);

} // namespace gsscoop::game
