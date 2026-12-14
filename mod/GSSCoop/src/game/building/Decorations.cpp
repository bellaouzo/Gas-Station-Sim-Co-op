#include "Decorations.h"

#include "Buildings.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "MapPurchases.h"

#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

FName to_name(const std::string& text)
{
    const std::wstring wide = widen(text);
    return FName(wide.c_str(), FNAME_Add);
}

const ArrayLayout k_hidden{L"DecorationsHidden", sizeof(FName)};

bool live_widget(UObject* obj)
{
    return obj && !obj->IsUnreachable() && !obj->HasAnyInternalFlags(EInternalObjectFlags::PendingKill) &&
           !obj->HasAnyFlags(RF_ClassDefaultObject) && !obj->HasAnyFlags(RF_ArchetypeObject);
}

} // namespace

std::vector<std::string> Decorations::hidden(UObject* game_state)
{
    return name_array(game_state, k_hidden);
}

bool Decorations::hide(UObject* camera, const std::string& map)
{
    FunctionCall call(camera, STR("UnloadDecorationLevel"));
    return call.set<FName>("LevelName", to_name(map)) && call.set<std::int32_t>("UUID", m_next_uuid++) && call.invoke();
}

bool Decorations::show(UObject* camera, const std::string& map)
{
    FunctionCall load(camera, STR("LoadDecorationLevel"));
    if (!load.set<FName>("LevelName", to_name(map)) || !load.set<std::int32_t>("UUID", m_next_uuid++) || !load.invoke())
    {
        return false;
    }
    FunctionCall landmarks(camera, STR("ShowAllActorsOnSameSpotLandmarks"));
    if (landmarks.set<bool>("bShow", false))
    {
        landmarks.invoke();
    }
    FunctionCall(camera, STR("UnloadCollidingLevels")).invoke();
    return true;
}

void Decorations::refresh_screens()
{
    std::vector<UObject*> found;
    find_all_of(STR("DecorationManagementContainer_WBP_C"), found);
    for (UObject* widget : found)
    {
        if (live_widget(widget))
        {
            FunctionCall(widget, STR("RefreshDecorationManagementTab")).invoke();
        }
    }
    MapPurchases::refresh_screens();
}

} // namespace gsscoop::game
