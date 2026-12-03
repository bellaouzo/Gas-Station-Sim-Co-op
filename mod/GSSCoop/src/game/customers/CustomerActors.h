#pragma once
// Finding customers among the AI. Game thread only.
#include <cstdint>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// The customer behind an AI controller (AI_Human_C), or null for anything else, employees included.
RC::Unreal::UObject* customer_of(RC::Unreal::UObject* controller);

// Who serves a customer's task (UTaskBase.Assistant). Employees call StartAssistant too; a puppet
// would be Other.
enum class Assistant : std::uint8_t
{
    None,
    LocalPlayer,
    Employee,
    Other,
};
Assistant assistant_of(RC::Unreal::UObject* task);

// Takes this game's own customers and their cars off the map; returns how many went.
int remove_local_customers();

// The job a customer's car was set up for (CustomerSpawnMsg.vehicle_setup), 0 if unknown.
std::uint8_t vehicle_setup(RC::Unreal::UObject* car);

} // namespace gsscoop::game
