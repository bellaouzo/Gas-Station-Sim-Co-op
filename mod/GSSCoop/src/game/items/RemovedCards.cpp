#include "RemovedCards.h"

#include "core/sync/CollectibleSync.h"
#include "game/engine/CachedObject.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <Unreal/FMemory.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr std::int32_t k_max_removed = 1000;

const Prop<UObject*> k_manager{L"CollectibleItemsManager"}; // GSSGameState
const ArrayLayout k_removed{L"RemovedCards", sizeof(RawSoftPtr)};

bool grow(RawArray& arr)
{
    if (arr.num < arr.max)
    {
        return true;
    }
    const std::int32_t max = arr.max < 4 ? 4 : arr.max * 2;
    void* data = (*GMalloc)->Realloc(arr.data, static_cast<std::size_t>(max) * sizeof(RawSoftPtr), 8);
    if (!data)
    {
        return false;
    }
    arr.data = static_cast<std::uint8_t*>(data);
    arr.max = max;
    return true;
}

} // namespace

UObject* card_manager()
{
    return k_manager.object(first_live_of(L"GSSGameState"));
}

std::vector<std::string> removed_cards(UObject* manager)
{
    std::vector<std::string> out;
    const RawArray* arr = k_removed.array(manager);
    for (std::int32_t i = 0; arr && i < arr->num && i < k_max_removed; ++i)
    {
        const auto* soft = reinterpret_cast<const RawSoftPtr*>(k_removed.entry(*arr, i));
        std::wstring sub;
        if (soft->sub_path_data && soft->sub_path_num > 1)
        {
            sub.assign(static_cast<const wchar_t*>(soft->sub_path_data),
                       static_cast<std::size_t>(soft->sub_path_num - 1));
        }
        out.push_back(core::join_soft_path(narrow(soft_ptr_path(*soft)), narrow(sub)));
    }
    return out;
}

// The game adds Conv_ObjectToSoftObjectReference(card). This entry has a null weak pointer instead, so the
// engine finds the actor by its path; the sub path's text is the engine's to free, so it comes from GMalloc.
bool add_removed(UObject* manager, const std::string& card)
{
    RawArray* arr = k_removed.array(manager);
    if (!arr || !GMalloc || !*GMalloc || arr->num >= k_max_removed || !grow(*arr))
    {
        return false;
    }
    const auto [asset, sub] = core::split_soft_path(card);
    RawSoftPtr entry = soft_ptr(widen(asset));
    const std::wstring text = widen(sub);
    if (!text.empty())
    {
        const auto chars = static_cast<std::int32_t>(text.size() + 1);
        void* copy = (*GMalloc)->Malloc(static_cast<std::size_t>(chars) * sizeof(wchar_t));
        if (!copy)
        {
            return false;
        }
        std::memcpy(copy, text.c_str(), static_cast<std::size_t>(chars) * sizeof(wchar_t));
        entry.sub_path_data = copy;
        entry.sub_path_num = chars;
        entry.sub_path_max = chars;
    }
    std::memcpy(k_removed.entry(*arr, arr->num), &entry, sizeof(entry));
    ++arr->num;
    return true;
}

} // namespace gsscoop::game
