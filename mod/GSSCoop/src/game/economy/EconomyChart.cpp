#include "EconomyChart.h"

#include "common/Platform.h"
#include "core/Hash.h"
#include "core/sync/ChartAdds.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/PropertyText.h"
#include "StationCounters.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <exception>
#include <format>
#include <span>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/FStrProperty.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UScriptStruct.hpp>

namespace gsscoop::game
{

using namespace RC::Unreal;

// TMap and TSet as laid out in UE 4.27: the sparse array of elements and its allocation bits, then the hash.
struct EconomyChart::RawMap
{
    std::uint8_t* data;
    std::int32_t num;
    std::int32_t max;
    std::uint32_t inline_bits[4];
    std::uint32_t* secondary_bits;
    std::int32_t num_bits;
    std::int32_t max_bits;
    std::int32_t first_free;
    std::int32_t num_free;
    std::uint8_t hash[0x18];

    bool sane() const
    {
        return num >= 0 && num <= k_max_elements && max >= num && num_free >= 0 && num_free <= num && num_bits >= num &&
               (num == 0 || data);
    }
    bool used(std::int32_t i) const
    {
        const std::uint32_t* bits = secondary_bits ? secondary_bits : inline_bits;
        return (bits[i >> 5] >> (i & 31)) & 1u;
    }

    static constexpr std::int32_t k_max_elements = 100000;
};

namespace
{

constexpr const char* k_system = "stats";

// Shipping exe, build 22000268: the class's first property (TotalMoneyEarned) is at 0x80 after a
// 0x30-byte UWorldSubsystem, and GetDailyEconomyInfo copies the map from this + 0x30. Elements are
// TPair<FString, FEconomyDayInfo> plus the hash links, 0x78 bytes.
constexpr std::size_t k_map_offset = 0x30;
constexpr std::size_t k_map_size = 0x50;
constexpr std::size_t k_first_property = 0x80;
constexpr std::size_t k_key_size = 0x10;
constexpr std::size_t k_value_offset = 0x10;
constexpr std::size_t k_value_size = 0x60;
constexpr std::size_t k_element_size = 0x78;
constexpr std::size_t k_total_offset = 0x58;
// lea rdx, [rcx+0x30] in GetDailyEconomyInfo's exec function, 0x47 bytes in
constexpr std::array<std::uint8_t, 4> k_map_read{0x48, 0x8D, 0x51, 0x30};
constexpr std::size_t k_code_window = 0x60;

struct RawString
{
    const wchar_t* data;
    std::int32_t num;
    std::int32_t max;
};
static_assert(sizeof(RawString) == k_key_size);

std::optional<std::string> key_of(const std::uint8_t* element)
{
    RawString s;
    std::memcpy(&s, element, sizeof(s));
    if (s.num <= 1 || s.num > static_cast<std::int32_t>(core::k_max_chart_key) + 1 || !s.data)
    {
        return std::nullopt;
    }
    return platform::wide_to_utf8(std::wstring_view(s.data, static_cast<std::size_t>(s.num - 1)));
}

std::string class_problem()
{
    auto* cls = static_cast<UClass*>(find_object(L"/Script/GSS2.EconomyTrackingSubsystem"));
    if (!cls)
    {
        return "no EconomyTrackingSubsystem class";
    }
    UStruct* super = cls->GetSuperStruct();
    if (!super || static_cast<std::size_t>(super->GetPropertiesSize()) != k_map_offset)
    {
        return "its base class is not 0x30 bytes";
    }
    for (FProperty* prop : TFieldRange<FProperty>(cls, EFieldIterationFlags::None))
    {
        if (static_cast<std::size_t>(prop->GetOffset_Internal()) < k_first_property)
        {
            return std::format("{} is at 0x{:X}, where the map should be", narrow(prop->GetName()),
                               prop->GetOffset_Internal());
        }
    }
    return {};
}

std::string map_type_problem(FProperty* ret, FProperty*& value_out)
{
    if (!ret || !ret->IsA<FMapProperty>() || static_cast<std::size_t>(ret->GetSize()) != k_map_size)
    {
        return "GetDailyEconomyInfo doesn't return a map";
    }
    auto* map = static_cast<FMapProperty*>(ret);
    FProperty* key = map->GetKeyProp();
    FProperty* value = map->GetValueProp();
    if (!key || !key->IsA<FStrProperty>() || !value || !value->IsA<FStructProperty>())
    {
        return "the map is not FString to a struct";
    }
    UStruct* entry = static_cast<FStructProperty*>(value)->GetStruct().Get();
    if (!entry || narrow(entry->GetName()) != "EconomyDayInfo" ||
        static_cast<std::size_t>(value->GetSize()) != k_value_size)
    {
        return "the map's value is not the 0x60-byte EconomyDayInfo";
    }
    FProperty* total = nullptr;
    for (FProperty* prop : TFieldRange<FProperty>(entry, EFieldIterationFlags::None))
    {
        if (narrow(prop->GetName()) == "TotalValue")
        {
            total = prop;
        }
    }
    if (!total || !total->IsA<FFloatProperty>() ||
        static_cast<std::size_t>(total->GetOffset_Internal()) != k_total_offset)
    {
        return "EconomyDayInfo.TotalValue is not a float at 0x58";
    }
    value_out = value;
    return {};
}

bool code_reads_map(UFunction* fn)
{
    const auto* code = reinterpret_cast<const std::uint8_t*>(fn->GetFuncPtr());
    if (!code)
    {
        return false;
    }
    const std::uint8_t* end = code + k_code_window;
    return std::search(code, end, k_map_read.begin(), k_map_read.end()) != end;
}

} // namespace

bool EconomyChart::check_layout()
{
    m_ok = false;
    m_map_prop = nullptr;
    m_value_prop = nullptr;
    std::string why;
    try
    {
        why = class_problem();
        auto* fn = static_cast<UFunction*>(find_object(L"/Script/GSS2.EconomyTrackingSubsystem:GetDailyEconomyInfo"));
        if (why.empty() && !fn)
        {
            why = "no GetDailyEconomyInfo";
        }
        if (why.empty())
        {
            why = map_type_problem(fn->GetReturnProperty(), m_value_prop);
        }
        if (why.empty() && !code_reads_map(fn))
        {
            why = "GetDailyEconomyInfo no longer reads the map at 0x30";
        }
        if (why.empty())
        {
            m_map_prop = fn->GetReturnProperty();
        }
    }
    catch (const std::exception& e)
    {
        why = std::format("the map property can't be read ({})", e.what());
    }
    if (!why.empty())
    {
        m_value_prop = nullptr;
        log_warn(k_system, "the PC economy charts won't sync: " + why);
        return false;
    }
    m_ok = true;
    return true;
}

UObject* EconomyChart::economy(double now)
{
    return m_ok ? m_objects.find(k_economy_class, now) : nullptr;
}

EconomyChart::RawMap* EconomyChart::map(UObject* economy) const
{
    static_assert(sizeof(RawMap) == k_map_size);
    if (!m_ok || !economy)
    {
        return nullptr;
    }
    auto* raw = reinterpret_cast<RawMap*>(reinterpret_cast<std::uint8_t*>(economy) + k_map_offset);
    return raw->sane() ? raw : nullptr;
}

std::optional<core::ChartScan> EconomyChart::scan(UObject* economy) const
{
    const RawMap* raw = map(economy);
    if (!raw)
    {
        return std::nullopt;
    }
    core::ChartScan out;
    out.reserve(static_cast<std::size_t>(raw->num - raw->num_free));
    for (std::int32_t i = 0; i < raw->num; ++i)
    {
        if (!raw->used(i))
        {
            continue;
        }
        const std::uint8_t* element = raw->data + static_cast<std::size_t>(i) * k_element_size;
        auto key = key_of(element);
        if (!key)
        {
            return std::nullopt;
        }
        float total = 0.f;
        std::memcpy(&total, element + k_value_offset + k_total_offset, sizeof(total));
        out.push_back({std::move(*key), total});
    }
    if (out.size() != static_cast<std::size_t>(raw->num - raw->num_free))
    {
        return std::nullopt;
    }
    return out;
}

std::optional<std::uint64_t> EconomyChart::stamp(UObject* economy) const
{
    const RawMap* raw = map(economy);
    if (!raw)
    {
        return std::nullopt;
    }
    core::Fnv1a hash;
    hash.add_int(raw->num).add_int(raw->num_free);
    std::int32_t used = 0;
    for (std::int32_t i = 0; i < raw->num; ++i)
    {
        if (!raw->used(i))
        {
            continue;
        }
        ++used;
        const std::uint8_t* element = raw->data + static_cast<std::size_t>(i) * k_element_size;
        RawString key;
        std::memcpy(&key, element, sizeof(key));
        if (key.num <= 1 || key.num > static_cast<std::int32_t>(core::k_max_chart_key) + 1 || !key.data)
        {
            return std::nullopt;
        }
        const auto* chars = reinterpret_cast<const std::uint8_t*>(key.data);
        hash.add_int(i).add(std::span(chars, static_cast<std::size_t>(key.num - 1) * sizeof(wchar_t)));
        hash.add(std::span(element + k_value_offset + k_total_offset, sizeof(float)));
    }
    if (used != raw->num - raw->num_free)
    {
        return std::nullopt;
    }
    return hash.value();
}

std::uint8_t* EconomyChart::find_value(UObject* economy, std::string_view key) const
{
    RawMap* raw = map(economy);
    if (!raw)
    {
        return nullptr;
    }
    for (std::int32_t i = 0; i < raw->num; ++i)
    {
        std::uint8_t* element = raw->data + static_cast<std::size_t>(i) * k_element_size;
        if (raw->used(i) && key_of(element) == key)
        {
            return element + k_value_offset;
        }
    }
    return nullptr;
}

std::optional<std::string> EconomyChart::export_entry(UObject* economy, std::string_view key) const
{
    const std::uint8_t* value = find_value(economy, key);
    if (!value)
    {
        return std::nullopt;
    }
    return export_text(m_value_prop, value, economy);
}

bool EconomyChart::write_entry(UObject* economy, std::string_view key, std::string_view text) const
{
    std::uint8_t* value = find_value(economy, key);
    if (!value)
    {
        return false;
    }
    // Imported into a fresh value first, so fields the text leaves out don't keep their old values.
    alignas(16) std::array<std::uint8_t, k_value_size> temp{};
    m_value_prop->InitializeValue(temp.data());
    const bool ok = import_text(m_value_prop, temp.data(), text, economy);
    if (ok)
    {
        m_value_prop->CopyCompleteValue(value, temp.data());
    }
    m_value_prop->DestroyValue(temp.data());
    return ok;
}

bool EconomyChart::add_entry(UObject* economy, std::string_view key, std::string_view text) const
{
    RawMap* raw = map(economy);
    if (!raw || find_value(economy, key))
    {
        return false;
    }
    const std::string all = export_text(m_map_prop, raw, economy);
    return write_all(economy, core::chart_map_append(all, key, text)) && find_value(economy, key);
}

bool EconomyChart::write_all(UObject* economy, std::string_view map_text) const
{
    RawMap* raw = map(economy);
    if (!raw)
    {
        return false;
    }
    alignas(16) std::array<std::uint8_t, k_map_size> temp{};
    m_map_prop->InitializeValue(temp.data());
    const bool ok = import_text(m_map_prop, temp.data(), map_text, economy);
    if (ok)
    {
        m_map_prop->CopyCompleteValue(raw, temp.data());
    }
    m_map_prop->DestroyValue(temp.data());
    return ok;
}

} // namespace gsscoop::game
