#include "KeyItemGrant.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <Unreal/UObject.hpp>

namespace gsscoop::game
{

using namespace RC::Unreal;

std::optional<bool> KeyItemGrant::has(const std::string& item, double now)
{
    UObject* character = m_local.character(now);
    UObject* items = character ? field_object(character, STR("ItemInventory")) : nullptr;
    if (!items)
    {
        return std::nullopt;
    }
    // The check a pickup makes when a save loads.
    FunctionCall call(items, STR("FindSoftItem"));
    if (!call.set<RawSoftPtr>("ItemClass", soft_ptr(widen(item))) || !call.invoke())
    {
        return std::nullopt;
    }
    return call.get<bool>("ReturnValue");
}

KeyGrant KeyItemGrant::give(const std::string& item, double now)
{
    if (m_local.game_loading(now) == true)
    {
        return KeyGrant::Wait;
    }
    const auto had = has(item, now);
    if (!had)
    {
        return KeyGrant::Wait;
    }
    if (*had)
    {
        return KeyGrant::Had;
    }
    FunctionCall add(field_object(m_local.character(now), STR("ItemInventory")), STR("AddSoftItem"));
    if (!(add.set<RawSoftPtr>("ItemSoftClass", soft_ptr(widen(item))) && add.set<std::int32_t>("Quantity", 1) &&
          add.set<bool>("IgnoreLimit", true) && add.invoke()) ||
        has(item, now) != true)
    {
        return KeyGrant::Failed;
    }
    return KeyGrant::Given;
}

} // namespace gsscoop::game
