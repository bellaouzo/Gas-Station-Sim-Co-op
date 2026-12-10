#pragma once
// The lottery machine and its two screens (docs/systems/machines.md). Game thread only.
#include "core/protocol/LotteryMessages.h"
#include "core/sync/LotterySync.h"

#include <optional>
#include <string>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// The live ALotteryMachine; there is one per world.
RC::Unreal::UObject* lottery_machine();
// Its Lottery_WBP_C screen and LotteryPrize_WBP_C sign.
RC::Unreal::UObject* lottery_screen(RC::Unreal::UObject* machine);
RC::Unreal::UObject* lottery_prize(RC::Unreal::UObject* machine);

// The path of the screen's handler for a button, as HookRegistry takes it.
std::string lottery_handler_path(core::LotteryButton button);
bool lottery_button_enabled(RC::Unreal::UObject* screen, core::LotteryButton button);
bool press_lottery_button(RC::Unreal::UObject* screen, core::LotteryButton button);

std::optional<core::LotteryScreenMsg> read_lottery(RC::Unreal::UObject* machine);
// The machine's fields and the screen's preset choice; no redraw.
void write_lottery(RC::Unreal::UObject* machine, const core::LotteryScreenMsg& msg);
// Redraws both screens and the lights after write_lottery.
void redraw_lottery(RC::Unreal::UObject* machine, const core::LotteryScreenMsg& msg, const core::LotteryRedraw& what);

// The section the machine stands in (MachineMapName); empty if unreadable.
std::string lottery_map(RC::Unreal::UObject* machine);
bool set_lottery_seconds(RC::Unreal::UObject* machine, int seconds);
std::string lottery_text(const core::LotteryScreenMsg& msg);

} // namespace gsscoop::game
