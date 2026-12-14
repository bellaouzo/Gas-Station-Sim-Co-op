#include "WheelAnim.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"
#include "PlayerVehicles.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <algorithm>
#include <cstring>
#include <Unreal/UObject.hpp>
#include <Windows.h>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::UObject;

// UE 4.27 layouts. FAnimNode_WheelHandler is FAnimNode_SkeletalControlBase (0xC8), TArray<FWheelLookupData>,
// then the FVehicleAnimInstanceProxy it poses from (0xE0 in all, as the dump says).
constexpr std::size_t k_node_proxy = 0xD8;
// FWheelSetup: WheelClass, then the FName BoneName.
constexpr std::size_t k_setup_bone = 0x8;
// FWheelAnimData: FName BoneName, FRotator RotOffset (pitch is the spin, yaw the steering), FVector LocOffset.
constexpr std::size_t k_wheel_size = 0x20;
constexpr std::size_t k_wheel_pitch = 0x8;
constexpr std::size_t k_wheel_yaw = 0xC;
// The proxy's wheel array is its last member; FAnimInstanceProxy is well under this.
constexpr std::size_t k_scan_end = 0x2000;
constexpr std::int32_t k_max_capacity = 64;

struct RawWheelHandler
{
    std::uint8_t node[k_node_proxy];
    const void* proxy;
};
static_assert(sizeof(RawWheelHandler) == 0xE0);

// UWheeledVehicleMovementComponent
const ArrayLayout k_wheels{L"Wheels", sizeof(UObject*)};
const ArrayLayout k_wheel_setups{L"WheelSetups", 0x20, {{L"BoneName", k_setup_bone, 8}}};
// UVehicleAnimInstance, and the wheel node of the vehicle's anim Blueprint. Not every anim instance a
// vehicle has is one, so a miss isn't logged.
const Prop<UObject*> k_movement_link{L"WheeledVehicleMovementComponent", Miss::Quiet};
const Prop<RawWheelHandler> k_wheel_handler{L"AnimGraphNode_WheelHandler", Miss::Quiet};
const LayoutTable k_layout{"vehicle wheels",
                           {{L"/Script/PhysXVehicles.WheeledVehicleMovementComponent", {&k_wheels, &k_wheel_setups}},
                            {L"/Script/PhysXVehicles.VehicleAnimInstance", {&k_movement_link}}}};

// The end of the committed region holding p, or 0 when p can't be read and written.
std::uintptr_t writable_until(const void* p)
{
    MEMORY_BASIC_INFORMATION info{};
    if (!p || VirtualQuery(p, &info, sizeof(info)) == 0 || info.State != MEM_COMMIT ||
        (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0 ||
        (info.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) == 0)
    {
        return 0;
    }
    return reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
}

bool writable(const void* p, std::size_t size)
{
    const std::uintptr_t end = writable_until(p);
    return end != 0 && reinterpret_cast<std::uintptr_t>(p) + size <= end;
}

UObject* movement_of(UObject* vehicle)
{
    return field_object(vehicle, STR("VehicleMovement"));
}

UObject** movement_link(UObject* anim)
{
    return k_movement_link.ptr(anim);
}

const void* node_proxy(UObject* anim)
{
    const RawWheelHandler* node = k_wheel_handler.ptr(anim);
    return node ? node->proxy : nullptr;
}

float call_float(UObject* obj, const wchar_t* function)
{
    FunctionCall call(obj, function);
    return call.invoke() ? call.get<float>("ReturnValue").value_or(0.f) : 0.f;
}

} // namespace

bool check_wheel_layout(std::string_view system)
{
    return check_layout(system, k_layout);
}

std::vector<core::WheelAngle> read_wheels(UObject* vehicle)
{
    std::vector<core::WheelAngle> out;
    UObject* movement = movement_of(vehicle);
    const RawArray* wheels = k_wheels.array(movement);
    if (!wheels || wheels->num <= 0 || static_cast<std::size_t>(wheels->num) > core::k_max_vehicle_wheels)
    {
        return out;
    }
    for (std::int32_t i = 0; i < wheels->num; ++i)
    {
        UObject* wheel = *reinterpret_cast<UObject* const*>(k_wheels.entry(*wheels, i));
        out.push_back(
            core::WheelAngle{call_float(wheel, STR("GetRotationAngle")), call_float(wheel, STR("GetSteerAngle"))});
    }
    return out;
}

bool WheelAnim::bind(UObject* vehicle, UObject* anim)
{
    unbind();
    UObject* movement = movement_of(vehicle);
    const RawArray* setups = k_wheel_setups.array(movement);
    const void* proxy = node_proxy(anim);
    if (!setups || setups->num <= 0 || setups->num > k_max_capacity || !proxy)
    {
        return false;
    }
    std::vector<std::uint64_t> bones(static_cast<std::size_t>(setups->num));
    for (std::size_t i = 0; i < bones.size(); ++i)
    {
        std::memcpy(&bones[i], k_wheel_setups.entry(*setups, static_cast<std::int32_t>(i)) + k_setup_bone,
                    sizeof(std::uint64_t));
    }
    // The array whose elements name the same bones, in the same order, is the proxy's WheelInstances.
    const auto base = reinterpret_cast<std::uintptr_t>(proxy);
    const std::uintptr_t end = std::min(writable_until(proxy), base + k_scan_end);
    for (std::uintptr_t at = base + sizeof(void*); at + sizeof(RawArray) <= end; at += sizeof(void*))
    {
        RawArray arr{};
        std::memcpy(&arr, reinterpret_cast<const void*>(at), sizeof(arr));
        if (arr.num != setups->num || arr.max < arr.num || arr.max > k_max_capacity || !arr.data ||
            (reinterpret_cast<std::uintptr_t>(arr.data) & 7) != 0 ||
            !writable(arr.data, static_cast<std::size_t>(arr.num) * k_wheel_size))
        {
            continue;
        }
        bool same = true;
        for (std::size_t i = 0; i < bones.size() && same; ++i)
        {
            same = std::memcmp(arr.data + i * k_wheel_size, &bones[i], sizeof(std::uint64_t)) == 0;
        }
        if (same)
        {
            m_anim = RC::Unreal::FWeakObjectPtr(anim);
            m_movement = RC::Unreal::FWeakObjectPtr(movement);
            m_proxy = proxy;
            m_offset = at - base;
            m_data = arr.data;
            m_count = arr.num;
            return true;
        }
    }
    return false;
}

std::uint8_t* WheelAnim::wheel_data(UObject* anim) const
{
    if (!m_data || anim != m_anim.Get() || node_proxy(anim) != m_proxy)
    {
        return nullptr;
    }
    RawArray arr{};
    std::memcpy(&arr, static_cast<const std::uint8_t*>(m_proxy) + m_offset, sizeof(arr));
    return arr.data == m_data && arr.num == m_count ? m_data : nullptr;
}

bool WheelAnim::write(UObject* vehicle, const std::vector<core::WheelAngle>& wheels)
{
    UObject* anim = m_anim.Get();
    std::uint8_t* data = wheel_data(anim);
    if (!data)
    {
        anim = vehicle_anim(vehicle);
        if (!anim || !bind(vehicle, anim))
        {
            return false;
        }
        data = m_data;
    }
    // Re-initialising the anim instance links it again.
    if (UObject** link = movement_link(anim); link && *link)
    {
        *link = nullptr;
    }
    const std::size_t count = std::min(static_cast<std::size_t>(m_count), wheels.size());
    for (std::size_t i = 0; i < count; ++i)
    {
        std::uint8_t* wheel = data + i * k_wheel_size;
        std::memcpy(wheel + k_wheel_pitch, &wheels[i].spin, sizeof(float));
        std::memcpy(wheel + k_wheel_yaw, &wheels[i].steer, sizeof(float));
    }
    return true;
}

void WheelAnim::unbind()
{
    UObject* anim = m_anim.Get();
    UObject* movement = m_movement.Get();
    if (UObject** link = movement_link(anim); link && !*link && movement)
    {
        *link = movement;
    }
    m_anim = RC::Unreal::FWeakObjectPtr();
    m_movement = RC::Unreal::FWeakObjectPtr();
    m_proxy = nullptr;
    m_offset = 0;
    m_data = nullptr;
    m_count = 0;
}

} // namespace gsscoop::game
