#include "NewItemPopup.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/RawTypes.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <Unreal/Engine/UDataTable.hpp>
#include <Unreal/FText.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_widget_class = "/Game/UI/WBP_NewItem.WBP_NewItem_C";
// FItemTestStruct, the DT_All_Items row the PC Tools tab builds each tool's card from.
constexpr std::size_t k_row_size = 0xC0;
constexpr std::size_t k_row_text = 0x10;
constexpr std::size_t k_row_class = 0x58;
constexpr std::size_t k_row_icon = 0x88;
// FItemStruct: Texture, then Name at 0x18.
constexpr std::size_t k_struct_name = 0x18;

// Borrowed FText bytes. SetTextPropertyByName copies its argument and FunctionCall never destroys the
// block, so the reference count stays right.
using RawText = std::array<std::uint8_t, 0x18>;

std::string path_of(const std::uint8_t* soft)
{
    return narrow(soft_ptr_path(*reinterpret_cast<const RawSoftPtr*>(soft)));
}

UObject* create_widget(UClass* cls, UObject* controller)
{
    auto* library = find_object_as<UObject>(STR("/Script/UMG.Default__WidgetBlueprintLibrary"));
    FunctionCall create(library, STR("Create"));
    if (!create.set<UObject*>("WorldContextObject", controller) || !create.set<UObject*>("WidgetType", cls) ||
        !create.set<UObject*>("OwningPlayer", controller) || !create.invoke())
    {
        return nullptr;
    }
    return create.get<UObject*>("ReturnValue").value_or(nullptr);
}

const std::uint8_t* find_row(UObject* game_state, const std::string& item)
{
    auto** table = game_state ? game_state->GetValuePtrByPropertyNameInChain<UObject*>(STR("DTAllItems")) : nullptr;
    if (!table || !*table || !is_a(*table, L"DataTable"))
    {
        return nullptr;
    }
    auto* data = static_cast<UDataTable*>(*table);
    UScriptStruct* row_struct = data->GetRowStruct();
    if (!row_struct || static_cast<std::size_t>(row_struct->GetPropertiesSize()) < k_row_size)
    {
        return nullptr;
    }
    for (const auto& pair : data->GetRowMap())
    {
        if (path_of(pair.Value + k_row_class) == item)
        {
            return pair.Value;
        }
    }
    return nullptr;
}

} // namespace

NewItemPopup::Look NewItemPopup::look_up(const std::string& item, double now)
{
    Look look;
    if (const std::uint8_t* row = find_row(m_singletons.find(L"GSSGameState", now), item))
    {
        look.name = row + k_row_text;
        const std::string icon = path_of(row + k_row_icon);
        look.icon = icon.empty() || icon == "None" ? nullptr : find_or_load_object(icon);
    }
    // The item's own defaults, for one with no row.
    UClass* cls = look.name && look.icon ? nullptr : m_classes.load_class(item);
    UObject* defaults = cls ? static_cast<UObject*>(cls->GetClassDefaultObject()) : nullptr;
    auto* own = defaults ? defaults->GetValuePtrByPropertyNameInChain<std::uint8_t>(STR("ItemStruct")) : nullptr;
    if (own)
    {
        look.name = look.name ? look.name : own + k_struct_name;
        look.icon = look.icon ? look.icon : *reinterpret_cast<UObject**>(own);
    }
    return look;
}

std::string NewItemPopup::show(const std::string& item, UObject* controller, double now)
{
    const Look look = look_up(item, now);
    UClass* cls = look.name ? m_classes.load_class(k_widget_class) : nullptr;
    UObject* widget = cls && controller ? create_widget(cls, controller) : nullptr;
    if (!widget)
    {
        return {};
    }
    // Set before AddToViewport, which runs the widget's Construct, as PC_Tool_WBP_C does.
    if (auto* icon = widget->GetValuePtrByPropertyNameInChain<UObject*>(STR("SetItemIcon")))
    {
        *icon = look.icon;
    }
    RawText text;
    std::memcpy(text.data(), look.name, text.size());
    auto* kismet = find_object_as<UObject>(STR("/Script/Engine.Default__KismetSystemLibrary"));
    FunctionCall set_name(kismet, STR("SetTextPropertyByName"));
    const bool named = set_name.set<UObject*>("Object", widget) &&
                       set_name.set<FName>("PropertyName", FName(STR("SetItemName"), FNAME_Add)) &&
                       set_name.set<RawText>("Value", text) && set_name.invoke();
    FunctionCall add(widget, STR("AddToViewport"));
    if (!named || !add.set<std::int32_t>("ZOrder", 0) || !add.invoke())
    {
        return {};
    }
    return narrow(reinterpret_cast<const FText*>(look.name)->ToString());
}

} // namespace gsscoop::game
