#pragma once
// The wheels of a player vehicle's mesh (docs/systems/vehicles.md). The anim Blueprint's WheelHandler node
// poses them from its proxy's wheel data, which FVehicleAnimInstanceProxy::PreUpdate copies from the PhysX
// vehicle every frame. While the vehicle only follows another player's poses PhysX is still, so WheelAnim
// unlinks the anim instance from the movement component (PreUpdate then leaves the data alone) and writes
// the angles itself. Game thread only.
#include "core/protocol/VehicleMessages.h"

#include <cstdint>
#include <string_view>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// The fields the wheels are read and written by; false and one error line if the game's differ.
bool check_wheel_layout(std::string_view system);
// Each wheel's GetRotationAngle and GetSteerAngle, in the movement component's Wheels order.
std::vector<core::WheelAngle> read_wheels(RC::Unreal::UObject* vehicle);

class WheelAnim
{
  public:
    WheelAnim() = default;
    WheelAnim(const WheelAnim&) = delete;
    WheelAnim& operator=(const WheelAnim&) = delete;

    // False when the vehicle's anim instance has no wheel data this can find.
    bool write(RC::Unreal::UObject* vehicle, const std::vector<core::WheelAngle>& wheels);
    // Links the anim instance to the movement component again, so PhysX poses the wheels. Call it before
    // dropping a WheelAnim that wrote.
    void unbind();

  private:
    bool bind(RC::Unreal::UObject* vehicle, RC::Unreal::UObject* anim);
    std::uint8_t* wheel_data(RC::Unreal::UObject* anim) const;

    RC::Unreal::FWeakObjectPtr m_anim;
    RC::Unreal::FWeakObjectPtr m_movement;
    const void* m_proxy{};
    std::size_t m_offset{}; // of the wheel array in the proxy
    std::uint8_t* m_data{};
    std::int32_t m_count{};
};

} // namespace gsscoop::game
