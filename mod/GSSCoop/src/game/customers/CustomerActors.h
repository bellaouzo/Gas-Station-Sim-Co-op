#pragma once
// Finding customers among the AI. Game thread only.

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// The customer behind an AI controller (AI_Human_C), or null for anything else, employees included.
RC::Unreal::UObject* customer_of(RC::Unreal::UObject* controller);

// Takes this game's own customers and their cars off the map; returns how many went.
int remove_local_customers();

} // namespace gsscoop::game
