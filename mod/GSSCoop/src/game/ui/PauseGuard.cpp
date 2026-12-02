#include "PauseGuard.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"

#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/World.hpp>

#include <cmath>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

UObject* gameplay_statics()
{
    return UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, STR("/Script/Engine.Default__GameplayStatics"));
}

bool pause_menu_open(UObject* pawn)
{
    FunctionCall get(pawn, STR("GetPauseMenu"));
    return get.valid() && get.invoke() && get.get<UObject*>("ReturnValue").value_or(nullptr) != nullptr;
}

} // namespace

void PauseGuard::install(HookRegistry& hooks)
{
    hooks.post("/Script/GSS2.GSSPlayerCharacter:SetPauseMenu", "pause", [this](HookCall& call) {
        if (m_active)
        {
            unpause(call.self(), call.get<UObject*>("NewPauseMenu").value_or(nullptr) != nullptr);
        }
    });
}

void PauseGuard::tick(UWorld* world, UObject* pawn)
{
    if (m_active && world && pawn)
    {
        unpause(pawn, pause_menu_open(pawn));
    }
}

void PauseGuard::unpause(UObject* context, bool menu_open)
{
    if (!m_statics)
    {
        m_statics = gameplay_statics();  // a class default object, alive for the whole process
    }
    UObject* statics = m_statics;
    if (!statics || !context)
    {
        return;
    }
    FunctionCall is_paused(statics, STR("IsGamePaused"));
    is_paused.set("WorldContextObject", context);
    if (is_paused.invoke() && is_paused.get<bool>("ReturnValue").value_or(false))
    {
        FunctionCall resume(statics, STR("SetGamePaused"));
        resume.set("WorldContextObject", context);
        resume.set("bPaused", false);
        resume.invoke();
        if (!m_reported)
        {
            log_info("pause", "kept the world running under the pause menu (co-op session)");
            m_reported = true;
        }
    }
    // Only with the menu open: the game may slow time on purpose elsewhere (sleep, cutscenes).
    if (!menu_open)
    {
        return;
    }
    FunctionCall dilation(statics, STR("GetGlobalTimeDilation"));
    dilation.set("WorldContextObject", context);
    if (dilation.invoke() && std::abs(dilation.get<float>("ReturnValue").value_or(1.0f) - 1.0f) > 0.001f)
    {
        FunctionCall reset(statics, STR("SetGlobalTimeDilation"));
        reset.set("WorldContextObject", context);
        reset.set("TimeDilation", 1.0f);
        reset.invoke();
    }
}

} // namespace gsscoop::game
