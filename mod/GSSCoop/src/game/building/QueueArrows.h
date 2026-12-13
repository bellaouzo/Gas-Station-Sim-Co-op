#pragma once
// A register's queue points: the arrows in its Waypoints, which the hammer places and the save keeps.
// Game thread only.
#include "core/protocol/HammerMessages.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// False, after one error line, if the registers aren't laid out as expected.
bool check_queue_layout(std::string_view system);

// Where each arrow stands, in order; nullopt if one can't be read.
std::optional<std::vector<core::QueuePoint>> read_queue(RC::Unreal::UObject* cash_desk);

// What a save load does: moves the arrows there are, adds the missing ones with CashShop:LoadQueuePoint,
// destroys the rest, then has the register count its queue again.
bool write_queue(RC::Unreal::UObject* cash_desk, const std::vector<core::QueuePoint>& points, std::string& why);

} // namespace gsscoop::game
