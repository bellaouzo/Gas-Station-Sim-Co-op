#include "TrunkContents.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/shop/WarehouseShare.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <set>
#include <string>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "trunks";

// FCollectiblesSlotStruct: FCollectibleCardStruct (0x98 bytes) then QuantityItem. The card's class is the
// soft pointer FCollectibleStruct.CollectibleCard at 0x60.
constexpr std::size_t k_card_slot_size = 0xA0;
constexpr std::size_t k_card_struct_size = 0x98;
constexpr std::size_t k_card_class = 0x60;
constexpr std::size_t k_card_quantity = 0x98;
constexpr int k_max_cards = 64;

// Passed by value to AddCollectibleCard and RemoveCollectibleCard. A plain copy borrows the FText and soft
// pointer references: the native copies its argument, and FunctionCall never destroys the block.
struct RawCard
{
    std::uint8_t bytes[k_card_struct_size];
};

std::set<std::string> g_logged;

void log_once(const std::string& what)
{
    if (g_logged.insert(what).second)
    {
        log_error(k_system, what);
    }
}

std::int32_t* int_field(UObject* obj, const wchar_t* name)
{
    return obj ? obj->GetValuePtrByPropertyNameInChain<std::int32_t>(name) : nullptr;
}

std::int32_t read_int(UObject* obj, const wchar_t* name)
{
    const std::int32_t* p = int_field(obj, name);
    return p ? *p : 0;
}

void write_int(UObject* obj, const wchar_t* name, std::int32_t value)
{
    if (std::int32_t* p = int_field(obj, name))
    {
        *p = value;
    }
}

FBoolProperty* bool_property(UObject* obj, const wchar_t* name)
{
    FProperty* prop = obj ? obj->GetPropertyByNameInChain(name) : nullptr;
    return prop && prop->IsA<FBoolProperty>() ? static_cast<FBoolProperty*>(prop) : nullptr;
}

UObject* lock_component(UObject* trunk)
{
    return field_object(trunk, STR("BP_LockComponent"));
}

// The trunk's card slots, if they are laid out as expected.
RawArray* card_slots(UObject* cards)
{
    FProperty* prop = cards ? cards->GetPropertyByNameInChain(STR("CollectibleSlots")) : nullptr;
    if (!prop || !prop->IsA<FArrayProperty>())
    {
        return nullptr;
    }
    FProperty* inner = static_cast<FArrayProperty*>(prop)->GetInner();
    if (!inner || static_cast<std::size_t>(inner->GetSize()) != k_card_slot_size)
    {
        log_once("trunk card slots are not laid out as expected; cards are left out");
        return nullptr;
    }
    auto* slots = prop->ContainerPtrToValuePtr<RawArray>(cards);
    return slots && slots->num >= 0 && slots->num <= 10000 ? slots : nullptr;
}

std::vector<core::TrunkItem> read_cards(UObject* cards)
{
    std::vector<core::TrunkItem> out;
    const RawArray* slots = card_slots(cards);
    if (!slots || !slots->data)
    {
        return out;
    }
    for (std::int32_t i = 0; i < slots->num; ++i)
    {
        const std::uint8_t* slot = slots->data + i * k_card_slot_size;
        const auto quantity = *reinterpret_cast<const std::int32_t*>(slot + k_card_quantity);
        const std::string path = narrow(soft_ptr_path(*reinterpret_cast<const RawSoftPtr*>(slot + k_card_class)));
        if (quantity > 0 && !path.empty() && path != "None")
        {
            out.push_back(core::TrunkItem{path, quantity});
        }
    }
    return out;
}

void clear_cards(UObject* cards)
{
    RawArray* slots = card_slots(cards);
    for (int guard = 0; slots && slots->data && slots->num > 0 && guard < k_max_cards; ++guard)
    {
        const std::int32_t before = slots->num;
        const std::uint8_t* last = slots->data + (before - 1) * k_card_slot_size;
        RawCard card;
        std::memcpy(card.bytes, last, sizeof(card.bytes));
        FunctionCall remove(cards, STR("RemoveCollectibleCard"));
        const bool ok =
            remove.set<RawCard>("CollectibleCardStruct", card) &&
            remove.set<std::int32_t>("Amount", *reinterpret_cast<const std::int32_t*>(last + k_card_quantity)) &&
            remove.invoke();
        if (!ok || slots->num >= before)
        {
            log_once("could not take a card out of a trunk; RemoveCollectibleCard is missing or did nothing");
            return;
        }
    }
}

// A card's struct comes from its class defaults: the trunk only needs the class to give the right card.
bool add_card(UObject* cards, const core::TrunkItem& card, ReplicaSpawner& classes)
{
    UClass* cls = classes.load_class(card.item_class);
    const auto dot = card.item_class.rfind('.');
    if (!cls || dot == std::string::npos)
    {
        return false;
    }
    const std::string cdo_path = card.item_class.substr(0, dot + 1) + "Default__" + card.item_class.substr(dot + 1);
    UObject* cdo = find_object_as<UObject>(widen(cdo_path).c_str());
    const auto* source = cdo ? cdo->GetValuePtrByPropertyNameInChain<RawCard>(STR("CollectibleCardStruct")) : nullptr;
    if (!source)
    {
        log_once(std::format("no card defaults for {}; that card is left out of trunks", card.item_class));
        return false;
    }
    FunctionCall add(cards, STR("AddCollectibleCard"));
    return add.set<RawCard>("CollectibleCardStruct", *source) && add.set<std::int32_t>("Amount", card.amount) &&
           add.invoke();
}

bool clear_items(UObject* inventory)
{
    FunctionCall clean(inventory, STR("CleanInventory"));
    if (!clean.invoke())
    {
        log_once("could not empty a trunk: InventoryComponent:CleanInventory is missing");
        return false;
    }
    if (auto* money = inventory->GetValuePtrByPropertyNameInChain<float>(STR("money")))
    {
        *money = 0.f;
    }
    return true;
}

} // namespace

UObject* trunk_of(UObject* car)
{
    UObject* component = car ? field_object(car, STR("MaskBack")) : nullptr;
    UObject* trunk = component ? field_object(component, STR("ChildActor")) : nullptr;
    return live_actor(trunk) && is_a(trunk, STR("BackMask")) ? trunk : nullptr;
}

core::TrunkLock read_lock(UObject* trunk)
{
    UObject* lock = lock_component(trunk);
    FBoolProperty* locked = bool_property(lock, STR("Locked?"));
    return core::TrunkLock{read_int(lock, STR("AvailableLockPicks")),
                           locked && locked->GetPropertyValueInContainer(lock)};
}

void write_lock(UObject* trunk, const core::TrunkLock& lock)
{
    UObject* component = lock_component(trunk);
    write_int(component, STR("AvailableLockPicks"), lock.picks);
    if (FBoolProperty* locked = bool_property(component, STR("Locked?")))
    {
        locked->SetPropertyValueInContainer(component, lock.locked);
    }
}

core::TrunkLootMsg read_trunk(UObject* trunk, core::NetId vehicle)
{
    core::TrunkLootMsg out;
    out.vehicle = vehicle;
    out.mask_difficulty = read_int(trunk, STR("LockDifficulty"));
    out.mask_picks = read_int(trunk, STR("AvailableLockPicks"));
    UObject* lock = lock_component(trunk);
    out.lock_difficulty = read_int(lock, STR("LockDifficulty"));
    const core::TrunkLock l = read_lock(trunk);
    out.lock_picks = l.picks;
    out.locked = l.locked;
    if (UObject* inventory = field_object(trunk, STR("ItemInventory")))
    {
        if (const auto* money = inventory->GetValuePtrByPropertyNameInChain<float>(STR("money")))
        {
            out.money = *money > 0.f && *money <= core::k_max_trunk_money ? *money : 0.f;
        }
        for (const auto& [item, amount] : inventory_counts(inventory))
        {
            out.items.push_back(core::TrunkItem{item, amount});
        }
    }
    out.cards = read_cards(field_object(trunk, STR("CollectiblesItemsInventory")));
    return out;
}

bool write_trunk(UObject* trunk, const core::TrunkLootMsg& state, ReplicaSpawner& classes)
{
    UObject* inventory = field_object(trunk, STR("ItemInventory"));
    if (!inventory || !clear_items(inventory))
    {
        return false;
    }
    write_int(trunk, STR("LockDifficulty"), state.mask_difficulty);
    write_int(trunk, STR("AvailableLockPicks"), state.mask_picks);
    write_int(lock_component(trunk), STR("LockDifficulty"), state.lock_difficulty);
    write_lock(trunk, core::lock_of(state));
    for (const auto& item : state.items)
    {
        FunctionCall add(inventory, STR("AddSoftItem"));
        if (!(add.set<RawSoftPtr>("ItemSoftClass", soft_ptr(widen(item.item_class))) &&
              add.set<std::int32_t>("Quantity", item.amount) && add.set<bool>("IgnoreLimit", true) && add.invoke()))
        {
            log_once("could not put an item into a trunk: AddSoftItem is missing or has other parameters");
            return false;
        }
    }
    if (auto* money = inventory->GetValuePtrByPropertyNameInChain<float>(STR("money")))
    {
        *money = state.money;
    }
    UObject* cards = field_object(trunk, STR("CollectiblesItemsInventory"));
    clear_cards(cards);
    for (const auto& card : state.cards)
    {
        if (cards && !add_card(cards, card, classes))
        {
            log_once(std::format("could not put card {} into a trunk", card.item_class));
        }
    }
    return true;
}

void empty_trunk(UObject* trunk)
{
    if (UObject* inventory = field_object(trunk, STR("ItemInventory")))
    {
        clear_items(inventory);
    }
    clear_cards(field_object(trunk, STR("CollectiblesItemsInventory")));
}

bool open_trunk(UObject* trunk)
{
    FunctionCall open(trunk, STR("OpenMask"));
    return open.set<bool>("Opened", true) && open.invoke();
}

std::vector<core::TrunkItem> take_cards(UObject* trunk)
{
    UObject* cards = field_object(trunk, STR("CollectiblesItemsInventory"));
    std::vector<core::TrunkItem> out = read_cards(cards);
    clear_cards(cards);
    return out;
}

std::size_t give_cards(UObject* collection, const std::vector<core::TrunkItem>& cards, ReplicaSpawner& classes)
{
    std::size_t given = 0;
    for (const auto& card : cards)
    {
        if (collection && add_card(collection, card, classes))
        {
            ++given;
        }
        else
        {
            log_once(std::format("could not give card {} to this player", card.item_class));
        }
    }
    return given;
}

void close_loot_panel(UObject* trunk)
{
    if (UObject* panel = field_object(trunk, STR("LootPanel")))
    {
        FunctionCall(panel, STR("RemoveFromParent")).invoke();
    }
}

} // namespace gsscoop::game
