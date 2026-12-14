#include "SaveSlotList.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/RawTypes.h"
#include "platform/SaveGuard.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <system_error>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{

using namespace RC::Unreal;

namespace
{

// FSavedSlotStruct (0xC8 bytes): IndexSlot at 0x10, GameMapName (FString) at 0x30, RealTime at 0x40,
// GameTime (FTimeStruct, Days at +8) at 0x48, LevelName (FString) at 0x68.
constexpr std::size_t k_row_size = 0xC8;
constexpr std::size_t k_row_index = 0x10;
constexpr std::size_t k_row_name = 0x30;
constexpr std::size_t k_row_time = 0x40;
constexpr std::size_t k_row_days = 0x48 + 0x8;
constexpr std::size_t k_row_level = 0x68;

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
    return find_first_of(STR("GSSGameInstance"));
}

std::string row_string(const std::uint8_t* row, std::size_t offset)
{
    RawString text;
    std::memcpy(&text, row + offset, sizeof(text));
    if (!text.data || text.num <= 1 || text.num > 1024)
    {
        return {};
    }
    return narrow(std::wstring_view(text.data, static_cast<std::size_t>(text.num - 1)));
}

std::string row_name(const std::uint8_t* row)
{
    return row_string(row, k_row_name);
}

// Drops the rows of the game's copy. Their strings leak, since nothing here can destroy them.
bool empty_slot_list(UObject* list)
{
    bool emptied = false;
    for (const auto* name : {STR("SavedSlotStruct"), STR("IDSlots")})
    {
        FProperty* prop = list ? list->GetPropertyByNameInChain(name) : nullptr;
        auto* rows = prop && prop->IsA<FArrayProperty>() ? prop->ContainerPtrToValuePtr<RawArray>(list) : nullptr;
        if (rows)
        {
            rows->num = 0;
            emptied = true;
        }
    }
    return emptied;
}

} // namespace

bool reload_slot_list()
{
    auto* instance = game_instance();
    auto* statics = find_object_as<UObject>(STR("/Script/Engine.Default__GameplayStatics"));
    auto** slots = instance ? instance->GetValuePtrByPropertyNameInChain<UObject*>(STR("SaveSlots")) : nullptr;
    if (!slots || !statics)
    {
        return false;
    }
    // A player who never saved has no slot list on disk, but the game's copy may still list the co-op saves
    // that were just set aside, which Continue would then try to load.
    std::error_code ec;
    const auto dir = platform::default_save_dir();
    if (!dir.empty() && !std::filesystem::exists(dir / "SaveSlots.sav", ec) && !ec)
    {
        return empty_slot_list(*slots);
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
        std::memcpy(&r.days, row + k_row_days, sizeof(r.days));
        r.level = row_string(row, k_row_level);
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
