#include "Gestures.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace gsscoop::core
{
namespace
{

// Customers taking one product off a shelf.
constexpr BodyAnim k_pick[] = {
    {"/Game/Assets/Characters/Animations/NPCs/Interactions/"
     "BaseNpc_PickingProductsUp_OnePick_02.BaseNpc_PickingProductsUp_OnePick_02",
     "/Game/Assets/Characters/Animations/NPCs/Interactions/"
     "BaseNpc_PickingProductsUp_OnePick_Montage.BaseNpc_PickingProductsUp_OnePick_Montage"},
    {"/Game/Assets/Characters/NewBaseMesh/Animations/Actions/"
     "BaseNpc_PickingProductsUp_OnePick_02.BaseNpc_PickingProductsUp_OnePick_02",
     "/Game/Assets/Characters/NewBaseMesh/Animations/Actions/"
     "Ma_Npc_PickingProductsUp_OnePick_02_Montage.Ma_Npc_PickingProductsUp_OnePick_02_Montage"},
    {"/Game/Assets/Characters/NewBaseMesh/Female/Animations/Actions/"
     "Fe_PickingProductsUp_OnePick_02.Fe_PickingProductsUp_OnePick_02",
     "/Game/Assets/Characters/NewBaseMesh/Female/Animations/Actions/"
     "Fe_PickingProductsUp_OnePick_02_Montage.Fe_PickingProductsUp_OnePick_02_Montage"},
};

// Cleaning employees picking litter off the ground.
constexpr BodyAnim k_pick_low[] = {
    {"/Game/Assets/Characters/Animations/NPCs/Interactions/NPC_Employee_PickingUpTrash.NPC_Employee_PickingUpTrash",
     "/Game/Assets/Characters/Animations/NPCs/Interactions/"
     "NPC_Employee_PickingUpTrash_Montage.NPC_Employee_PickingUpTrash_Montage"},
    {"/Game/Assets/Characters/NewBaseMesh/Animations/Employees/Cleaning/Ma_TrashPicking.Ma_TrashPicking",
     "/Game/Assets/Characters/NewBaseMesh/Animations/Employees/Cleaning/"
     "Ma_TrashPicking_Montage.Ma_TrashPicking_Montage"},
    {"/Game/Assets/Characters/NewBaseMesh/Female/Animations/Employees/Fe_TrashPicking.Fe_TrashPicking",
     "/Game/Assets/Characters/NewBaseMesh/Female/Animations/Employees/"
     "Fe_TrashPicking_Montage.Fe_TrashPicking_Montage"},
};

// Employees restocking a shelf, at three heights.
constexpr BodyAnim k_put_high[] = {
    {"/Game/Assets/Characters/Animations/NPCs/Interactions/"
     "NPC_Employee_ShelvesRestock_High.NPC_Employee_ShelvesRestock_High",
     "/Game/Assets/Characters/Animations/NPCs/Interactions/"
     "NPC_Employee_ShelvesRestock_High_Montage.NPC_Employee_ShelvesRestock_High_Montage"},
    {"/Game/Assets/Characters/NewBaseMesh/Animations/Actions/"
     "Ma_Employee_ShelvesRestock_High.Ma_Employee_ShelvesRestock_High",
     "/Game/Assets/Characters/NewBaseMesh/Animations/Actions/"
     "Ma_Employee_ShelvesRestock_High_Montage.Ma_Employee_ShelvesRestock_High_Montage"},
    {"/Game/Assets/Characters/NewBaseMesh/Female/Animations/Employees/"
     "Fe_Employee_ShelvesRestock_High.Fe_Employee_ShelvesRestock_High",
     "/Game/Assets/Characters/NewBaseMesh/Female/Animations/Employees/"
     "Fe_Employee_ShelvesRestock_High_Montage.Fe_Employee_ShelvesRestock_High_Montage"},
};

constexpr BodyAnim k_put_mid[] = {
    {"/Game/Assets/Characters/Animations/NPCs/Interactions/"
     "NPC_Employee_ShelvesRestock_Mid.NPC_Employee_ShelvesRestock_Mid",
     "/Game/Assets/Characters/Animations/NPCs/Interactions/"
     "NPC_Employee_ShelvesRestock_Mid_Montage.NPC_Employee_ShelvesRestock_Mid_Montage"},
    {"/Game/Assets/Characters/NewBaseMesh/Animations/Actions/"
     "Ma_Employee_ShelvesRestock_Mid.Ma_Employee_ShelvesRestock_Mid",
     "/Game/Assets/Characters/NewBaseMesh/Animations/Actions/"
     "Ma_Employee_ShelvesRestock_Mid_Montage.Ma_Employee_ShelvesRestock_Mid_Montage"},
    {"/Game/Assets/Characters/NewBaseMesh/Female/Animations/Employees/"
     "Fe_Employee_ShelvesRestock_Mid.Fe_Employee_ShelvesRestock_Mid",
     "/Game/Assets/Characters/NewBaseMesh/Female/Animations/Employees/"
     "Fe_Employee_ShelvesRestock_Mid_Montage.Fe_Employee_ShelvesRestock_Mid_Montage"},
};

constexpr BodyAnim k_put_low[] = {
    {"/Game/Assets/Characters/Animations/NPCs/Interactions/"
     "NPC_Employee_ShelvesRestock_Low.NPC_Employee_ShelvesRestock_Low",
     "/Game/Assets/Characters/Animations/NPCs/Interactions/"
     "NPC_Employee_ShelvesRestock_Low_Montage.NPC_Employee_ShelvesRestock_Low_Montage"},
    {"/Game/Assets/Characters/NewBaseMesh/Animations/Actions/"
     "Ma_Employee_ShelvesRestock_Low.Ma_Employee_ShelvesRestock_Low",
     "/Game/Assets/Characters/NewBaseMesh/Animations/Actions/"
     "Ma_Employee_ShelvesRestock_Low_Montage.Ma_Employee_ShelvesRestock_Low_Montage"},
    {"/Game/Assets/Characters/NewBaseMesh/Female/Animations/Employees/"
     "Fe_Employee_ShelvesRestock_Low.Fe_Employee_ShelvesRestock_Low",
     "/Game/Assets/Characters/NewBaseMesh/Female/Animations/Employees/"
     "Fe_Employee_ShelvesRestock_Low_Montage.Fe_Employee_ShelvesRestock_Low_Montage"},
};

// Customers throwing their litter away.
constexpr BodyAnim k_throw[] = {
    {"/Game/Assets/Characters/Animations/NPCs/Interactions/GSS_NPCBase_ThrowingTrash.GSS_NPCBase_ThrowingTrash",
     "/Game/Assets/Characters/Animations/NPCs/Interactions/"
     "GSS_NPCBase_ThrowingTrash_Montage.GSS_NPCBase_ThrowingTrash_Montage"},
    {"/Game/Assets/Characters/NewBaseMesh/Animations/Actions/Ma_ThrowingTrash_00.Ma_ThrowingTrash_00",
     "/Game/Assets/Characters/NewBaseMesh/Animations/Actions/Ma_ThrowingTrash_00_Montage.Ma_ThrowingTrash_00_Montage"},
    {"/Game/Assets/Characters/NewBaseMesh/Female/Animations/Actions/Fe_ThrowingTrash_00.Fe_ThrowingTrash_00",
     "/Game/Assets/Characters/NewBaseMesh/Female/Animations/Actions/"
     "Fe_ThrowingTrash_00_Montage.Fe_ThrowingTrash_00_Montage"},
};

// Cleaning employees emptying a bin: only the reach in, without the loop and the end.
constexpr BodyAnim k_empty_bin[] = {
    {"/Game/Assets/Characters/Animations/NPCs/Interactions/"
     "NPC_Employee_TrashCanEmptyStart.NPC_Employee_TrashCanEmptyStart",
     "/Game/Assets/Characters/Animations/NPCs/Interactions/"
     "NPC_Employee_TrashCanEmpty_Montage.NPC_Employee_TrashCanEmpty_Montage"},
    {"/Game/Assets/Characters/NewBaseMesh/Animations/Employees/Cleaning/"
     "Ma_EmployeeEmptyTrash_Start.Ma_EmployeeEmptyTrash_Start",
     "/Game/Assets/Characters/NewBaseMesh/Animations/Employees/Cleaning/Ma_EmployeeEmptyTrash.Ma_EmployeeEmptyTrash"},
    {"/Game/Assets/Characters/NewBaseMesh/Female/Animations/Employees/"
     "Fe_EmployeeEmptyTrash_Start.Fe_EmployeeEmptyTrash_Start",
     "/Game/Assets/Characters/NewBaseMesh/Female/Animations/Employees/"
     "Fe_EmployeeEmptyTrash_Montage.Fe_EmployeeEmptyTrash_Montage"},
};

// Cashier employees scanning, the loop between their start and end.
constexpr BodyAnim k_scan[] = {
    {"/Game/Assets/Characters/Animations/NPCs/Interactions/NPC_Employee_ScannerLoop.NPC_Employee_ScannerLoop",
     "/Game/Assets/Characters/Animations/NPCs/Interactions/"
     "NPC_Employee_ScannerStart_Montage.NPC_Employee_ScannerStart_Montage"},
    {"/Game/Assets/Characters/NewBaseMesh/Animations/Employees/CashRegister/Ma_Scanning_Loop.Ma_Scanning_Loop",
     "/Game/Assets/Characters/NewBaseMesh/Animations/Employees/CashRegister/Ma_Scanning.Ma_Scanning"},
    {"/Game/Assets/Characters/NewBaseMesh/Female/Animations/Employees/Fe_Scanning_Loop.Fe_Scanning_Loop",
     "/Game/Assets/Characters/NewBaseMesh/Female/Animations/Employees/Fe_Scanning_Montage.Fe_Scanning_Montage"},
};

// Fuelling employees holding the nozzle in a car.
constexpr BodyAnim k_fuel[] = {
    {"/Game/Assets/Characters/Animations/NPCs/Interactions/BaseNPC_Fueling_IdleLoop.BaseNPC_Fueling_IdleLoop",
     "/Game/Assets/Characters/Animations/NPCs/Interactions/NPC_Employee_Fueling_Montage.NPC_Employee_Fueling_Montage"},
    {"/Game/Assets/Characters/NewBaseMesh/Animations/Employees/Fueling/Ma_Fueling_Loop.Ma_Fueling_Loop",
     "/Game/Assets/Characters/NewBaseMesh/Animations/Employees/Fueling/Ma_Fueling_Montage.Ma_Fueling_Montage"},
    {"/Game/Assets/Characters/NewBaseMesh/Female/Animations/Employees/Fe_Fueling_Loop.Fe_Fueling_Loop",
     "/Game/Assets/Characters/NewBaseMesh/Female/Animations/Employees/Fe_Fueling_Montage.Fe_Fueling_Montage"},
};

// Control rotations come as 0 to 360; looking down is then above 270.
float signed_pitch(float pitch)
{
    const float wrapped = std::fmod(pitch, 360.f);
    return wrapped >= 180.f ? wrapped - 360.f : wrapped < -180.f ? wrapped + 360.f : wrapped;
}

bool names_any(const std::vector<std::string>& names, std::initializer_list<std::string_view> parts)
{
    return std::ranges::any_of(names, [&](const std::string& name) {
        return std::ranges::any_of(parts, [&](std::string_view part) { return name.find(part) != std::string::npos; });
    });
}

} // namespace

std::span<const BodyAnim> gesture_anims(Gesture gesture)
{
    switch (gesture)
    {
    case Gesture::PickUp:
    case Gesture::Use:
        return k_pick;
    case Gesture::PickUpLow:
    case Gesture::BagLitter:
        return k_pick_low;
    case Gesture::PutHigh:
        return k_put_high;
    case Gesture::PutMid:
        return k_put_mid;
    case Gesture::PutLow:
        return k_put_low;
    case Gesture::Throw:
        return k_throw;
    case Gesture::EmptyBin:
        return k_empty_bin;
    case Gesture::Scan:
        return k_scan;
    case Gesture::Fuel:
        return k_fuel;
    }
    return {};
}

bool gesture_loops(Gesture gesture)
{
    return gesture == Gesture::Scan || gesture == Gesture::Fuel;
}

std::string_view gesture_name(Gesture gesture)
{
    static constexpr std::array<std::string_view, 12> k_names = {
        "nothing",       "picks up", "picks up from the floor", "puts down high", "puts down",
        "puts down low", "throws",   "empties a bin",           "bags litter",    "uses",
        "scans",         "fuels"};
    const auto i = static_cast<std::size_t>(gesture);
    return i < k_names.size() ? k_names[i] : k_names[0];
}

Gesture pick_up_gesture(float pitch)
{
    pitch = signed_pitch(pitch);
    return pitch < k_low_pitch ? Gesture::PickUpLow : Gesture::PickUp;
}

Gesture put_down_gesture(float pitch)
{
    pitch = signed_pitch(pitch);
    if (pitch < k_low_pitch)
    {
        return Gesture::PutLow;
    }
    return pitch > k_high_pitch ? Gesture::PutHigh : Gesture::PutMid;
}

std::optional<Gesture> HandWatch::step(std::uint64_t held, bool last_exists, float pitch, double now)
{
    const std::uint64_t was = m_held;
    const bool started = m_started;
    m_held = held;
    m_started = true;
    if (settling())
    {
        const float at = m_release_pitch;
        if (last_exists && held == 0 && now - m_release_at < k_settle)
        {
            return std::nullopt;
        }
        m_release_at = -1.0;
        return last_exists ? Gesture::Throw : put_down_gesture(at);
    }
    if (!started || held == was)
    {
        return std::nullopt;
    }
    if (held != 0)
    {
        return pick_up_gesture(pitch);
    }
    if (!last_exists)
    {
        return put_down_gesture(pitch);
    }
    m_release_at = now;
    m_release_pitch = pitch;
    return std::nullopt;
}

std::optional<Gesture> click_gesture(const std::vector<std::string>& target, Hands hands)
{
    if (target.empty() || hands == Hands::Tool)
    {
        return std::nullopt;
    }
    if (hands == Hands::TrashBag)
    {
        if (names_any(target, {"TrashBinSmall"}))
        {
            return Gesture::EmptyBin;
        }
        if (names_any(target, {"TrashItem"}))
        {
            return Gesture::BagLitter;
        }
        return std::nullopt;
    }
    // Shown by HandWatch, the register and pump watch, or the people themselves.
    if (names_any(target, {"Product", "TrashItem", "TrashBin", "Container_BP", "00_Stand", "CashShop", "FuelStation",
                           "FuelPistol", "Character", "Human", "Customer", "KeyItem"}))
    {
        return std::nullopt;
    }
    return Gesture::Use;
}

bool GestureGate::allow(double now)
{
    if (m_last >= 0.0 && now - m_last < k_gap)
    {
        return false;
    }
    m_last = now;
    return true;
}

} // namespace gsscoop::core
