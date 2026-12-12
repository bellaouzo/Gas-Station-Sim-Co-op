#include "SaveLoad.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"

#include <string>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{

using namespace RC::Unreal;

namespace
{

UObject* game_instance()
{
    return UObjectGlobals::FindFirstOf(STR("GSSGameInstance"));
}

} // namespace

bool begin_save_load(std::string_view slot)
{
    UObject* instance = game_instance();
    if (!instance)
    {
        log_warn("saves", "no GSSGameInstance; can't load a save directly");
        return false;
    }
    FunctionCall init(instance, STR("InitLoadGame"));
    if (!init.set_string("USaveGame", widen(slot)) || !init.invoke())
    {
        log_warn("saves", "could not call GSSGameInstance:InitLoadGame");
        return false;
    }
    // The menu's loading screen; MapToOpen stays None, as F9 passes it.
    FunctionCall screen(instance, STR("ShowLoadScreen"));
    screen.set("bCondition", true);
    if (!screen.invoke())
    {
        log_warn("saves", "could not show the loading screen (ShowLoadScreen); loading without it");
    }
    return true;
}

bool open_level(UObject* context, std::string_view level)
{
    auto* statics =
        UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, STR("/Script/Engine.Default__GameplayStatics"));
    if (!statics || !context || level.empty())
    {
        return false;
    }
    const std::wstring name = widen(level);
    FunctionCall open(statics, STR("OpenLevel"));
    open.set("WorldContextObject", context);
    open.set("LevelName", FName(name.c_str(), FNAME_Add));
    open.set("bAbsolute", false);
    return open.invoke();
}

std::optional<bool> game_instance_loading()
{
    UObject* instance = game_instance();
    const auto* loading = instance ? instance->GetValuePtrByPropertyNameInChain<bool>(STR("bIsGameLoading")) : nullptr;
    return loading ? std::optional<bool>(*loading) : std::nullopt;
}

} // namespace gsscoop::game
