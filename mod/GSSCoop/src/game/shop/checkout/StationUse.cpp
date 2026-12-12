#include "StationUse.h"

#include "CashRegister.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"

#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

const Prop<bool> k_fill_finished{L"FinishedMinigame"}; // FuelMiniGame_C

bool g_ending = false;

class Ending
{
  public:
    Ending() : m_was(std::exchange(g_ending, true)) {}
    ~Ending() { g_ending = m_was; }
    Ending(const Ending&) = delete;
    Ending& operator=(const Ending&) = delete;

  private:
    bool m_was;
};

UObject* nozzle(UObject* pump)
{
    return field_object(field_object(pump, STR("Pistolet")), STR("ChildActor"));
}

bool in_viewport(UObject* widget)
{
    FunctionCall shown(widget, STR("IsInViewport"));
    return shown.invoke() && shown.get<bool>("ReturnValue").value_or(false);
}

} // namespace

bool cancel_checkout(UObject* station)
{
    if (!cash::minigame_active(station))
    {
        return false;
    }
    Ending ending;
    FunctionCall cancel(station, STR("CancelMinigame"));
    return cancel.set<bool>("bIsPressed", true) && cancel.invoke() && !cash::minigame_active(station);
}

UObject* nozzle_user(UObject* pump)
{
    return field_object(nozzle(pump), STR("PistolUser"));
}

// The pump's fuel cap adds the minigame widget to the viewport and the widget removes itself when the
// fill ends, so a finished one still waiting for garbage collection is not in the viewport.
UObject* running_fill(UObject* pump)
{
    if (!nozzle_user(pump))
    {
        return nullptr;
    }
    std::vector<UObject*> found;
    find_all_of(STR("FuelMiniGame_C"), found);
    for (UObject* fill : found)
    {
        if (field_object(fill, STR("FuelStation")) == pump && !k_fill_finished.get(fill).value_or(false) &&
            in_viewport(fill))
        {
            return fill;
        }
    }
    return nullptr;
}

bool stop_fill(UObject* fill)
{
    Ending ending;
    return FunctionCall(fill, STR("StopFuel")).invoke() && !in_viewport(fill);
}

bool put_back_nozzle(UObject* pump)
{
    UObject* pistol = nozzle(pump);
    UObject* user = field_object(pistol, STR("PistolUser"));
    if (!user)
    {
        return false;
    }
    Ending ending;
    FunctionCall put(pistol, STR("PutDownPistol"));
    if (!put.set<UObject*>("FuelStationRef", pump) || !put.invoke())
    {
        return false;
    }
    // PistolUse calls this right after PutDownPistol when the player clicks the pump.
    UObject* task = field_object(cash::current_user(pump), STR("CurrentActiveTask"));
    if (task && field_object(task, STR("Assistant")) == user)
    {
        FunctionCall(task, STR("StopAssistant")).invoke();
    }
    return !field_object(pistol, STR("PistolUser"));
}

bool ending_use()
{
    return g_ending;
}

} // namespace gsscoop::game
