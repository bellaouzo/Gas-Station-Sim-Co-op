#include "UnlockTags.h"

#include "core/Hash.h"
#include "core/sync/UnlockSync.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <span>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// FUnlockableGameplayStuffState and FUnlockableUIState: FGameplayTag (one FName), then the state enum.
struct RawUnlockState
{
    FName tag;
    std::uint8_t state;
    std::uint8_t pad[3];
};
static_assert(sizeof(RawUnlockState) == 0xC);

constexpr std::size_t k_entry_size = 0xC;
const ArrayLayout k_gameplay{L"UnlockableGameplayStuffStates", k_entry_size, {{L"Tag", 0x0, 8}, {L"State", 0x8, 1}}};
const ArrayLayout k_ui{L"UnlockableUIStates", k_entry_size, {{L"Tag", 0x0, 8}, {L"State", 0x8, 1}}};
const LayoutTable k_layout{"unlock tags", {{L"/Script/GSS2.ActionManagerSubsystem", {&k_gameplay, &k_ui}}}};
// Far more than the game has; a bigger count is a bad read.
constexpr std::int32_t k_max_entries = 4096;

std::optional<std::vector<core::UnlockTag>> read_array(const ArrayLayout& layout, UObject* manager)
{
    const RawArray* arr = layout.array(manager);
    if (!arr || arr->num < 0 || arr->num > k_max_entries || (arr->num > 0 && !arr->data))
    {
        return std::nullopt;
    }
    std::vector<core::UnlockTag> out;
    out.reserve(static_cast<std::size_t>(arr->num));
    for (std::int32_t i = 0; i < arr->num; ++i)
    {
        RawUnlockState raw;
        std::memcpy(&raw, layout.entry(*arr, i), sizeof(raw));
        out.push_back({narrow(raw.tag.ToString()), raw.state});
    }
    return core::normalize_unlocks(std::move(out));
}

bool hash_array(const ArrayLayout& layout, UObject* manager, core::Fnv1a& hash)
{
    const RawArray* arr = layout.array(manager);
    if (!arr || arr->num < 0 || arr->num > k_max_entries || (arr->num > 0 && !arr->data))
    {
        return false;
    }
    hash.add_int(arr->num);
    for (std::int32_t i = 0; i < arr->num; ++i)
    {
        // the tag and its state, without the padding after them
        hash.add(std::span<const std::uint8_t>(layout.entry(*arr, i), offsetof(RawUnlockState, pad)));
    }
    return true;
}

bool call_setter(UObject* manager, const wchar_t* function, const char* param, const std::string& tag,
                 std::uint8_t state)
{
    if (!manager || tag.empty())
    {
        return false;
    }
    const std::wstring wide = widen(tag);
    RawUnlockState raw{FName(wide.c_str(), FNAME_Add), state, {}};
    FunctionCall call(manager, function);
    return call.set<RawUnlockState>(param, raw) && call.invoke();
}

bool is_unlocked(const std::vector<core::UnlockTag>& list, const std::string& tag, std::uint8_t unlocked)
{
    const auto it = std::find_if(list.begin(), list.end(), [&](const core::UnlockTag& t) { return t.tag == tag; });
    return it != list.end() && it->state == unlocked;
}

} // namespace

bool UnlockTags::check_layout(const char* system)
{
    return game::check_layout(system, k_layout);
}

std::optional<core::UnlockTagsMsg> UnlockTags::read(UObject* manager)
{
    if (!manager)
    {
        return std::nullopt;
    }
    auto gameplay = read_array(k_gameplay, manager);
    auto ui = read_array(k_ui, manager);
    if (!gameplay || !ui)
    {
        return std::nullopt;
    }
    return core::UnlockTagsMsg{std::move(*gameplay), std::move(*ui)};
}

std::optional<std::uint64_t> UnlockTags::stamp(UObject* manager)
{
    core::Fnv1a hash;
    if (!manager || !hash_array(k_gameplay, manager, hash) || !hash_array(k_ui, manager, hash))
    {
        return std::nullopt;
    }
    return hash.value();
}

bool UnlockTags::set_gameplay(UObject* manager, const std::string& tag, std::uint8_t state)
{
    return call_setter(manager, STR("SetUnlockableGameplayStuffState"), "NewUnlockableGameplayStuffState", tag, state);
}

bool UnlockTags::set_ui(UObject* manager, const std::string& tag, std::uint8_t state)
{
    return call_setter(manager, STR("SetUnlockableUIPartState"), "NewUnlockableUIState", tag, state);
}

UnlockTags::Applied UnlockTags::unlock(UObject* manager, const core::UnlockSet& set)
{
    Applied out;
    const auto now = read(manager);
    if (!now)
    {
        out.failed = static_cast<int>(set.gameplay.size() + set.ui.size());
        return out;
    }
    for (const auto& tag : set.gameplay)
    {
        if (!is_unlocked(now->gameplay, tag, core::k_stuff_unlocked))
        {
            ++(set_gameplay(manager, tag, core::k_stuff_unlocked) ? out.changed : out.failed);
        }
    }
    for (const auto& tag : set.ui)
    {
        if (!is_unlocked(now->ui, tag, core::k_ui_unlocked))
        {
            ++(set_ui(manager, tag, core::k_ui_unlocked) ? out.changed : out.failed);
        }
    }
    return out;
}

std::optional<std::size_t> UnlockTags::still_locked(UObject* manager, const core::UnlockSet& set)
{
    const auto now = read(manager);
    if (!now)
    {
        return std::nullopt;
    }
    std::size_t locked = 0;
    for (const auto& tag : set.gameplay)
    {
        locked += !is_unlocked(now->gameplay, tag, core::k_stuff_unlocked);
    }
    for (const auto& tag : set.ui)
    {
        locked += !is_unlocked(now->ui, tag, core::k_ui_unlocked);
    }
    return locked;
}

} // namespace gsscoop::game
