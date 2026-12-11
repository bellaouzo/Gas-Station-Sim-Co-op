#include "Buildings.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"

#include <cstring>
#include <format>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr std::int32_t k_max_names = 4096;

std::wstring soft_target_path(const RawSoftPtr& soft)
{
    std::wstring path = soft_ptr_path(soft);
    if (soft.sub_path_data && soft.sub_path_num > 1)
    {
        path += L':';
        path.append(static_cast<const wchar_t*>(soft.sub_path_data), static_cast<std::size_t>(soft.sub_path_num - 1));
    }
    return path;
}

} // namespace

std::vector<std::string> name_array(UObject* obj, const wchar_t* property)
{
    std::vector<std::string> out;
    const auto* arr = obj ? obj->GetValuePtrByPropertyNameInChain<RawArray>(property) : nullptr;
    if (!arr || !arr->data || arr->num <= 0 || arr->num > k_max_names)
    {
        return out;
    }
    out.reserve(static_cast<std::size_t>(arr->num));
    for (std::int32_t i = 0; i < arr->num; ++i)
    {
        FName name;
        std::memcpy(&name, arr->data + static_cast<std::size_t>(i) * sizeof(FName), sizeof(FName));
        std::string text = narrow(name.ToString());
        if (!text.empty() && text != "None")
        {
            out.push_back(std::move(text));
        }
    }
    return out;
}

std::string object_name(UObject* obj)
{
    return obj ? narrow(obj->GetName()) : std::string("(none)");
}

UObject* Buildings::game_state(double now)
{
    return m_singletons.find(L"GSSGameState", now);
}

std::vector<UObject*> Buildings::all(double now)
{
    std::vector<UObject*> out;
    UObject* gs = game_state(now);
    const auto* arr = gs ? gs->GetValuePtrByPropertyNameInChain<RawArray>(STR("Buildings")) : nullptr;
    if (!arr || !arr->data || arr->num <= 0 || arr->num > 256)
    {
        return out;
    }
    for (std::int32_t i = 0; i < arr->num; ++i)
    {
        UObject* actor = reinterpret_cast<UObject**>(arr->data)[i];
        if (live_actor(actor))
        {
            out.push_back(actor);
        }
    }
    return out;
}

std::optional<std::int32_t> Buildings::level(UObject* building)
{
    const auto* p =
        building ? building->GetValuePtrByPropertyNameInChain<std::int32_t>(STR("CurrentActorLevel")) : nullptr;
    return p ? std::optional<std::int32_t>(*p) : std::nullopt;
}

UObject* Buildings::open_pc_screen(UObject** hud_out)
{
    std::vector<UObject*> huds;
    UObjectGlobals::FindAllOf(STR("GSS_NewHud"), huds);
    for (UObject* hud : huds)
    {
        const auto* open =
            live_actor(hud) ? hud->GetValuePtrByPropertyNameInChain<RawArray>(STR("FocusedWidgets")) : nullptr;
        if (!open || !open->data || open->num <= 0 || open->num > 64)
        {
            continue;
        }
        for (std::int32_t i = 0; i < open->num; ++i)
        {
            UObject* widget = reinterpret_cast<UObject**>(open->data)[i];
            if (widget && !widget->IsUnreachable() && is_a(widget, L"WBP_MainPC_C"))
            {
                if (hud_out)
                {
                    *hud_out = hud;
                }
                return widget;
            }
        }
    }
    return nullptr;
}

bool Buildings::close_pc_screen()
{
    UObject* hud = nullptr;
    UObject* widget = open_pc_screen(&hud);
    if (!widget)
    {
        return false;
    }
    FunctionCall close(hud, STR("DestroyGSSWidget"));
    return close.set<UObject*>("WidegtToDestory", widget) && close.invoke();
}

bool Buildings::set_level(UObject* building, std::int32_t level, bool from_save)
{
    FunctionCall call(building, STR("SetActorLevel"));
    return call.set<std::int32_t>("Level", level) && call.set<bool>("bLoadedFromSaveGame", from_save) &&
           call.set<bool>("bNewVersion", false) && call.invoke();
}

std::optional<std::int32_t> Buildings::target_level(UObject* technology)
{
    const auto* p =
        technology ? technology->GetValuePtrByPropertyNameInChain<std::int32_t>(STR("BuildingLevel")) : nullptr;
    return p ? std::optional<std::int32_t>(*p) : std::nullopt;
}

UObject* Buildings::building_of(UObject* technology, double now)
{
    const auto* soft = technology ? technology->GetValuePtrByPropertyNameInChain<RawSoftPtr>(STR("Building")) : nullptr;
    if (!soft)
    {
        return nullptr;
    }
    const std::wstring path = soft_target_path(*soft);
    if (UObject* found = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, path); live_actor(found))
    {
        return found;
    }
    // The soft path names the level the building was placed in; match the object name if that differs.
    const auto dot = path.rfind(L'.');
    const std::wstring short_name = dot == std::wstring::npos ? path : path.substr(dot + 1);
    for (UObject* building : all(now))
    {
        if (building->GetName() == short_name)
        {
            return building;
        }
    }
    return nullptr;
}

std::string Buildings::upgrade(UObject* technology, double now, core::Refusal& refusal)
{
    refusal = core::Refusal::Other;
    UObject* building = building_of(technology, now);
    const auto target = target_level(technology);
    const auto current = level(building);
    if (!building || !target || !current)
    {
        return "its building isn't found here";
    }
    if (*target != *current + 1)
    {
        refusal = *target <= *current ? core::Refusal::Owned : core::Refusal::NotNext;
        return std::format("{} is at level {}, and this node is level {}", object_name(building), *current, *target);
    }
    UObject* manager = m_singletons.find(L"BP_TechTreeManager_C", now);
    FunctionCall cost(manager, STR("CheckUnlockCost"));
    if (!cost.set<UObject*>("Technology", technology) || !cost.set<bool>("WithoutPay", false) || !cost.invoke())
    {
        return "the host's tech tree manager or its CheckUnlockCost isn't there";
    }
    if (!cost.get<bool>("CanUnlock").value_or(false))
    {
        const core::UnlockConditions met{
            cost.get<bool>("MoneyCondition").value_or(false), cost.get<bool>("QuestCondition").value_or(false),
            cost.get<bool>("BuildingLevelCondition").value_or(false), cost.get<bool>("ItemsCondition").value_or(false),
            cost.get<bool>("ContractPoints").value_or(false)};
        refusal = core::refusal_of(met);
        return std::format("the game says no (money {}, quest {}, building level {}, items {}, contract points {})",
                           met.money, met.quest, met.building_level, met.items, met.contract_points);
    }
    if (!set_level(building, *target, false))
    {
        return "it was paid for, but SetActorLevel is missing";
    }
    return {};
}

} // namespace gsscoop::game
