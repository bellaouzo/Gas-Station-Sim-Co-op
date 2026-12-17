// MainMenuButtons running the menu's own Continue and New Game.
#include "core/ScopedSet.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"
#include "MainMenuButtons.h"

#include <string>
#include <string_view>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

const Prop<bool> k_widget_enabled{L"bIsWidgetEnabled"}; // InteractableUserWidget_C
constexpr const wchar_t* k_continue_handler =
    STR("BndEvt__ContinueButton_K2Node_ComponentBoundEvent_1_OnClicked__DelegateSignature");
constexpr const wchar_t* k_new_game_handler =
    STR("BndEvt__NewGameButton_K2Node_ComponentBoundEvent_2_OnClicked__DelegateSignature");

// What the base game's map button passes.
constexpr const wchar_t* k_base_map_path = STR("/Game/DriveableCar_basic/Maps/DemoMapka");

} // namespace

bool MainMenuButtons::continue_latest_save()
{
    UObject* overview = m_overview.Get();
    if (!overview || overview->IsUnreachable())
    {
        return false;
    }
    // The menu fills in the Continue target about 2 s after it opens (UpdateContinueButton), and only then
    // enables the button. Running the handler before that does nothing.
    UObject* button = field_object(overview, STR("ContinueButton"));
    if (!k_widget_enabled.get(button).value_or(false))
    {
        return false;
    }
    FunctionCall run(overview, k_continue_handler);
    if (!run.valid())
    {
        if (!std::exchange(m_continue_missing_logged, true))
        {
            log_warn("menu", "the menu's Continue handler was not found; load your save by hand");
        }
        return false;
    }
    return run.invoke();
}

bool MainMenuButtons::open_new_game()
{
    UObject* overview = m_overview.Get();
    if (!overview || overview->IsUnreachable())
    {
        return false;
    }
    FunctionCall run(overview, k_new_game_handler);
    if (!run.valid() || !run.invoke())
    {
        log_warn("menu", "the menu's New Game handler was not found; use the game's New Game button");
        return false;
    }
    return true;
}

bool MainMenuButtons::start_new_game(std::string_view map)
{
    UObject* overview = m_overview.Get();
    if (!overview || overview->IsUnreachable() || map.empty())
    {
        return false;
    }
    const std::wstring path = map == "DemoMapka" ? std::wstring(k_base_map_path) : widen(map);
    FunctionCall run(overview, STR("OnMapSelected"));
    if (!run.set("MapToOpen", FName(path.c_str(), FNAME_Add)))
    {
        log_warn("menu", "the menu's OnMapSelected was not found; can't start a new game");
        return false;
    }
    core::ScopedSet starting(m_starting_new_game, true);
    return run.invoke();
}

} // namespace gsscoop::game
