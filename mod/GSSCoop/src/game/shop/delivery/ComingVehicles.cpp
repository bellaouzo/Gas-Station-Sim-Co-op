#include "ComingVehicles.h"

#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"

#include <cstring>
#include <format>
#include <Unreal/FMemory.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr std::int32_t k_max_entries = 10'000;

// The AI manager's TArray<TSubclassOf<AGSSWheeledVehicle>>, grown and shrunk in place.
const ArrayLayout k_coming{L"ComingVehicles", sizeof(UObject*)};
const ArrayLayout k_to_spawn{L"VehiclesToSpawn", sizeof(RawSoftPtr)};

std::string name_of(UObject* cls)
{
    return cls ? narrow(cls->GetName()) : std::string("null");
}

} // namespace

bool sane_array(const RawArray* arr)
{
    return arr && arr->num >= 0 && arr->num <= arr->max && arr->max < k_max_entries && (arr->num == 0 || arr->data);
}

RawArray* coming_vehicles(UObject* ai_manager)
{
    RawArray* arr = k_coming.array(ai_manager);
    return sane_array(arr) ? arr : nullptr;
}

UObject* coming_at(const RawArray& arr, std::int32_t i)
{
    return reinterpret_cast<UObject**>(arr.data)[i];
}

std::int32_t find_coming(const RawArray& arr, const std::wstring& name)
{
    for (std::int32_t i = 0; i < arr.num; ++i)
    {
        if (UObject* cls = coming_at(arr, i); cls && cls->GetName() == name)
        {
            return i;
        }
    }
    return -1;
}

std::int32_t count_coming(const RawArray& arr, const std::wstring& name)
{
    std::int32_t n = 0;
    for (std::int32_t i = 0; i < arr.num; ++i)
    {
        if (UObject* cls = coming_at(arr, i); cls && cls->GetName() == name)
        {
            ++n;
        }
    }
    return n;
}

bool append_coming(RawArray& arr, UObject* cls)
{
    if (arr.num == arr.max)
    {
        if (!GMalloc || !*GMalloc)
        {
            return false;
        }
        const std::int32_t max = arr.max < 4 ? 4 : arr.max * 2;
        void* data = (*GMalloc)->Realloc(arr.data, static_cast<std::size_t>(max) * sizeof(UObject*), 8);
        if (!data)
        {
            return false;
        }
        arr.data = static_cast<std::uint8_t*>(data);
        arr.max = max;
    }
    reinterpret_cast<UObject**>(arr.data)[arr.num++] = cls;
    return true;
}

void remove_coming(RawArray& arr, std::int32_t at)
{
    if (at < 0 || at >= arr.num)
    {
        return;
    }
    std::memmove(arr.data + at * sizeof(UObject*), arr.data + (at + 1) * sizeof(UObject*),
                 static_cast<std::size_t>(arr.num - at - 1) * sizeof(UObject*));
    --arr.num;
}

std::string coming_vehicles_text(UObject* ai_manager)
{
    const RawArray* arr = coming_vehicles(ai_manager);
    if (!arr)
    {
        return "unreadable";
    }
    std::string out;
    for (std::int32_t i = 0; i < arr->num; ++i)
    {
        out += (out.empty() ? "" : ", ") + name_of(coming_at(*arr, i));
    }
    return out.empty() ? "empty" : out;
}

// TArray<TSoftClassPtr<AGSSWheeledVehicle>>
std::string vehicles_to_spawn_text(UObject* ai_manager)
{
    const RawArray* arr = k_to_spawn.array(ai_manager);
    if (!sane_array(arr))
    {
        return "unreadable";
    }
    std::string out;
    for (std::int32_t i = 0; i < arr->num; ++i)
    {
        const auto& soft = reinterpret_cast<const RawSoftPtr*>(arr->data)[i];
        out += (out.empty() ? "" : ", ") + short_class_name(narrow(soft_ptr_path(soft)));
    }
    return std::format("{} entries{}{}", arr->num, out.empty() ? "" : ": ", out);
}

} // namespace gsscoop::game
