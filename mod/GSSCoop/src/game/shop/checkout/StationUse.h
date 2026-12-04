#pragma once
// Ending the local player's use of a register or pump through the game's own controls, for when its
// customer goes away or another player won the station. Game thread only.

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// Cancels the register's checkout, as its F key does (CashShop:CancelMinigame). The customer's task
// ends as failed. False if no checkout was running or it is still running.
bool cancel_checkout(RC::Unreal::UObject* station);

// The player holding the pump's nozzle, in hand or in a car's tank.
RC::Unreal::UObject* nozzle_user(RC::Unreal::UObject* pump);
// The fuel minigame running at this pump, or null.
RC::Unreal::UObject* running_fill(RC::Unreal::UObject* pump);
// Ends a fill as letting go of the trigger does (FuelMiniGame_C:StopFuel): the pump pays its customer
// and the nozzle goes back by itself.
bool stop_fill(RC::Unreal::UObject* fill);
// Hangs a nozzle held in hand back on its pump, as clicking the pump does: PutDownPistol, then
// StopAssistant on the customer it was taken for.
bool put_back_nozzle(RC::Unreal::UObject* pump);

// True while one of the calls above runs. A replica's task result from it must not reach the host.
bool ending_use();

} // namespace gsscoop::game
