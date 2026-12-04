#include "SaveSlotList.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{

using namespace RC::Unreal;

namespace
{

// FSavedSlotStruct (0xC8 bytes): IndexSlot at 0x10, GameMapName (FString) at 0x30, RealTime at 0x40.
constexpr std::size_t k_row_size = 0xC8;
constexpr std::size_t k_row_index = 0x10;
constexpr std::size_t k_row_name = 0x30;
constexpr std::size_t k_row_time = 0x40;

struct RawString
{
    const wchar_t* data;
    std::int32_t num; // characters, with the terminator
    std::int32_t max;
};

struct RawRow
{
    std::uint8_t bytes[k_row_size];
};

UObject* game_instance()
{
    return UObjectGlobals::FindFirstOf(STR("GSSGameInstance"));
}

std::string row_name(const std::uint8_t* row)
{
    RawString text;
    std::memcpy(&text, row + k_row_name, sizeof(text));
    if (!text.data || text.num <= 1 || text.num > 1024)
    {
        return {};
    }
    return narrow(std::wstring_view(text.data, static_cast<std::size_t>(text.num - 1)));
}

} // namespace

bool reload_slot_list()
{
    auto* instance = game_instance();
    auto* statics =
        UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, STR("/Script/Engine.Default__GameplayStatics"));
    auto** slots = instance ? instance->GetValuePtrByPropertyNameInChain<UObject*>(STR("SaveSlots")) : nullptr;
    if (!slots || !statics)
    {
        return false;
    }
    // The generic PC save system ignores the user index.
    FunctionCall load(statics, STR("LoadGameFromSlot"));
    load.set_string("SlotName", L"SaveSlots");
    load.set<std::int32_t>("UserIndex", 0);
    if (!load.invoke())
    {
        return false;
    }
    auto* loaded = load.get<UObject*>("ReturnValue").value_or(nullptr);
    if (!loaded)
    {
        return false;
    }
    // The game instance holds the only reference, so the old list is collected and every later save
    // writes this one.
    *slots = loaded;
    return true;
}

std::vector<platform::SlotRow> read_slot_list()
{
    std::vector<platform::SlotRow> out;
    auto* instance = game_instance();
    auto** slots = instance ? instance->GetValuePtrByPropertyNameInChain<UObject*>(STR("SaveSlots")) : nullptr;
    UObject* list = slots ? *slots : nullptr;
    FProperty* prop = list ? list->GetPropertyByNameInChain(STR("SavedSlotStruct")) : nullptr;
    if (!prop || !prop->IsA<FArrayProperty>())
    {
        return out;
    }
    FProperty* inner = static_cast<FArrayProperty*>(prop)->GetInner();
    if (!inner || static_cast<std::size_t>(inner->GetSize()) != k_row_size)
    {
        log_warn("saves", "the save list is not laid out as expected");
        return out;
    }
    const auto* rows = prop->ContainerPtrToValuePtr<RawArray>(list);
    if (!rows || !rows->data || rows->num <= 0 || rows->num > 10000)
    {
        return out;
    }
    for (std::int32_t i = 0; i < rows->num; ++i)
    {
        const std::uint8_t* row = rows->data + static_cast<std::size_t>(i) * k_row_size;
        platform::SlotRow r;
        r.name = row_name(row);
        std::memcpy(&r.index, row + k_row_index, sizeof(r.index));
        std::memcpy(&r.real_time, row + k_row_time, sizeof(r.real_time));
        out.push_back(std::move(r));
    }
    return out;
}

std::string continue_slot()
{
    FunctionCall last(game_instance(), STR("GetLastSaveGame"));
    // The returned struct is never destroyed, so its strings leak; this runs once per restore.
    if (!last.invoke())
    {
        return {};
    }
    const auto row = last.get<RawRow>("ReturnValue");
    return row ? row_name(row->bytes) : std::string();
}

} // namespace gsscoop::game
