#include "LevelTrunks.h"

#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/shop/WarehouseShare.h"
#include "TrunkContents.h"

#include <format>
#include <string>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "trunks";

std::string describe(const std::vector<core::TrunkItem>& items)
{
    std::string out;
    for (const auto& item : items)
    {
        const auto dot = item.item_class.rfind('.');
        out += std::format("{}{} x{}", out.empty() ? "" : ", ",
                           dot == std::string::npos ? item.item_class : item.item_class.substr(dot + 1), item.amount);
    }
    return out.empty() ? "nothing" : out;
}

bool change_item(UObject* inventory, const core::TrunkItem& item, bool add)
{
    FunctionCall call(inventory, add ? STR("AddSoftItem") : STR("RemoveSoftItem"));
    return call.set<RawSoftPtr>("ItemSoftClass", soft_ptr(widen(item.item_class))) &&
           call.set<std::int32_t>("Quantity", item.amount) && (!add || call.set<bool>("IgnoreLimit", true)) &&
           call.invoke();
}

} // namespace

void LevelTrunks::scan(EntityRegistry& entities, const std::set<UObject*>& car_trunks, double now)
{
    if (!m_scan.due(now))
    {
        return;
    }
    std::vector<UObject*> found;
    find_all_of(STR("BackMask"), found);
    for (UObject* trunk : found)
    {
        // Loaded with its level, so every machine has it under the same path. A customer car's trunk is a
        // child actor spawned with the car.
        if (!live_actor(trunk) || !trunk->HasAnyFlags(RF_WasLoaded) || car_trunks.contains(trunk))
        {
            continue;
        }
        const core::NetId id = entities.add(trunk);
        if (id != core::k_no_entity && m_ids.insert(id).second)
        {
            log_info(k_system, std::format("level trunk {} is entity {}; its loot and lock are the host's",
                                           narrow(trunk->GetName()), id));
        }
    }
}

void LevelTrunks::clear()
{
    m_ids.clear();
    m_scan.reset();
}

UObject* LevelTrunks::trunk(const EntityRegistry& entities, core::NetId id)
{
    UObject* actor = entities.actor(id);
    return live_actor(actor) && is_a(actor, STR("BackMask")) ? actor : nullptr;
}

UObject* LevelTrunks::inventory(const wchar_t* name, double now)
{
    UObject* character = m_local.character(now);
    return character ? field_object(character, name) : nullptr;
}

std::optional<core::LevelLoot> LevelTrunks::open_for_other(UObject* trunk, double now)
{
    UObject* items = inventory(STR("ItemInventory"), now);
    const core::StockCounts before = items ? inventory_counts(items) : core::StockCounts{};
    core::LevelLoot loot;
    loot.cards = take_cards(trunk);
    if (!open_trunk(trunk))
    {
        log_warn(k_system,
                 std::format("could not open {} here: 00_MaskBack_C:OpenMask is missing", narrow(trunk->GetName())));
        return std::nullopt;
    }
    close_loot_panel(trunk); // the panel is the picker's, not this player's
    if (items)
    {
        // The tutorial trunk puts its painting in during the open itself, so what to hand over is what came out.
        loot.items = core::items_gained(before, inventory_counts(items));
        for (const auto& item : loot.items)
        {
            if (!change_item(items, item, false))
            {
                log_warn(k_system, std::format("could not take {} back from this player; both players keep it",
                                               describe({item})));
            }
        }
    }
    log_info(k_system, std::format("opened {} here for another player: items {}, cards {}", narrow(trunk->GetName()),
                                   describe(loot.items), describe(loot.cards)));
    return loot;
}

void LevelTrunks::receive(const core::LevelLoot& loot, ReplicaSpawner& classes, double now)
{
    if (UObject* items = inventory(STR("ItemInventory"), now))
    {
        for (const auto& item : loot.items)
        {
            if (!change_item(items, item, true))
            {
                log_warn(k_system, std::format("could not add {} to this player's inventory", describe({item})));
            }
        }
    }
    else if (!loot.items.empty())
    {
        log_warn(k_system, std::format("no inventory here for {}; the trunk's items are lost", describe(loot.items)));
    }
    const std::size_t cards = give_cards(inventory(STR("CollectiblesItemsInventory"), now), loot.cards, classes);
    log_info(k_system, std::format("got the level trunk's loot from the host: items {}, {} of {} cards",
                                   describe(loot.items), cards, loot.cards.size()));
}

} // namespace gsscoop::game
