#pragma once
// The game's own side notifications on the left of the HUD ("Customer at [FUEL] xN", "Fuel delivery next
// to [STATION]"), kept by GSS_NotificationManager_WBP_C. Game thread only.
#include <cstdint>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game::notice
{

// ENotificationType
constexpr std::uint8_t k_car_wash = 0;
constexpr std::uint8_t k_garage = 1;
constexpr std::uint8_t k_fuel_delivery = 3;
constexpr std::uint8_t k_register = 8;
constexpr std::uint8_t k_fuel = 9;

RC::Unreal::UObject* find_manager();
// The manager's line of this type for ordinary (not VIP) characters, or null.
RC::Unreal::UObject* find_line(RC::Unreal::UObject* manager, std::uint8_t type);
// Every such line, oldest first; more than one is a leftover.
std::vector<RC::Unreal::UObject*> find_lines(RC::Unreal::UObject* manager, std::uint8_t type);
bool create(RC::Unreal::UObject* manager, std::uint8_t type);
bool remove(RC::Unreal::UObject* manager, RC::Unreal::UObject* line);

} // namespace gsscoop::game::notice
