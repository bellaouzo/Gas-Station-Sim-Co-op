#pragma once
// Reading and changing a register (ACashShop) and a customer's inventory in place, for RemoteCheckout.
// Game thread only.
#include "core/protocol/CustomerMessages.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{
class EntityRegistry;
}

namespace gsscoop::game::cash
{

inline constexpr const char* k_system = "checkout";
inline constexpr const char* k_cash_task = "/Game/Blueprints/AI/Humans/Task/GoToCash.GoToCash_C";
inline constexpr const char* k_cash_task_name = "GoToCash_C";
inline constexpr std::uint8_t k_task_ignore = 2; // ETaskResult::TaskIgnore

const char* result_text(std::uint8_t result);
// The registers (ACashShop) among the registered stations.
std::vector<std::pair<core::NetId, RC::Unreal::UObject*>> registers(const EntityRegistry& entities);

// ACashShop's basket arrays are TArray<FCashShopProduct>: UClass* ProductClass, int32 ItemAmount, int32 scanned.
inline constexpr std::size_t k_product_size = 0x10;
// AInteractableActor.Waypoints is TArray<FWayPoint>: AAICharacterBase* AICharacterBase, UArrowComponent*
// ArrowComponent.
inline constexpr std::size_t k_waypoint_size = 0x10;

void set_object(RC::Unreal::UObject* obj, const wchar_t* field, RC::Unreal::UObject* value);
void set_waiting(RC::Unreal::UObject* station, bool waiting);
void set_int(RC::Unreal::UObject* obj, const wchar_t* field, std::int32_t value);
// Empties the basket a checkout works from. The entries hold no owned memory, so dropping them is enough.
void clear_basket(RC::Unreal::UObject* station);
bool minigame_active(RC::Unreal::UObject* station);
RC::Unreal::UObject* current_user(RC::Unreal::UObject* station);
std::int32_t array_size(RC::Unreal::UObject* obj, const wchar_t* field);
std::int32_t int_field(RC::Unreal::UObject* obj, const wchar_t* field);
std::int32_t carried(RC::Unreal::UObject* pawn);
// Everything the register keeps about a checkout, to see what a finished one leaves behind.
std::string register_state(RC::Unreal::UObject* station, RC::Unreal::UObject* replica);
bool call_with_actor(RC::Unreal::UObject* self, const wchar_t* function, const char* param, RC::Unreal::UObject* actor);
std::string class_name(RC::Unreal::UObject* obj);
// What the register lists once the customer has put its products down: the same basket a local
// checkout would scan.
std::vector<core::BasketItem> register_lines(RC::Unreal::UObject* station);
// What the customer carries. A first test read twice the register's count from it, so it is only the fallback.
std::vector<core::BasketItem> inventory_lines(RC::Unreal::UObject* pawn);
std::string describe(const std::vector<core::BasketItem>& items);

} // namespace gsscoop::game::cash
