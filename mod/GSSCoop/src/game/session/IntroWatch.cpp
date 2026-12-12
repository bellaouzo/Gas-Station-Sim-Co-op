#include "IntroWatch.h"

#include "common/Platform.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "SaveLoad.h"

#include <format>
#include <string>

namespace gsscoop::game
{
namespace
{

using Phase = core::IntroState::Phase;

constexpr const char* k_intro_map = "DemoMapka";
// ReceiveBeginPlay usually runs before the hooks are found again after the map load; the first tick in
// the world covers that case.
constexpr const char* k_begin_play = "/Game/DriveableCar_basic/Maps/DemoMapka.DemoMapka_C:ReceiveBeginPlay";
constexpr const char* k_sequence_done = "/Game/DriveableCar_basic/Maps/DemoMapka.DemoMapka_C:StartQuestLogicLevelBp";
constexpr const char* k_create_ui = "/Game/DriveableCar_basic/Maps/DemoMapka.DemoMapka_C:CreateUI";
constexpr const char* k_start_game = "/Game/Blueprints/GSSGameState_BP.GSSGameState_BP_C:StartGame";
constexpr const char* k_control_back =
    "/Game/Blueprints/PlayerCharacter_BP.PlayerCharacter_BP_C:SetPlayerPosition__FinishedFunc";

} // namespace

void IntroWatch::install(HookRegistry& hooks)
{
    hooks.pre(k_begin_play, "intro", [this](HookCall&) {
        const bool loading = game_instance_loading().value_or(false);
        log_info("intro", std::format("DemoMapka begins play ({})", loading ? "loading a save" : "a new game"));
        m_state.on_begin_play(loading, platform::now_seconds());
    });
    hooks.pre(k_sequence_done, "intro", [this](HookCall&) { m_state.on_sequence_finished(platform::now_seconds()); });
    hooks.post(k_create_ui, "intro", [this](HookCall&) { m_state.on_game_started(platform::now_seconds()); });
    hooks.post(k_start_game, "intro", [this](HookCall&) { m_state.on_game_started(platform::now_seconds()); });
    hooks.post(k_control_back, "intro", [this](HookCall&) {
        if (m_state.running())
        {
            log_info("intro", "the player can move again after waking up");
        }
    });
}

void IntroWatch::on_load_map()
{
    m_state.on_map_load();
    m_logged = Phase::None;
    m_started_at = 0;
}

void IntroWatch::tick(double now, std::string_view map, bool has_pawn, bool from_save, std::optional<bool> game_loading)
{
    if (!m_state.seen() && has_pawn && !map.empty() && !map.starts_with("Menu"))
    {
        m_state.on_world_seen(map == k_intro_map, from_save, game_loading, now);
        log_info("intro", std::format("in {}: {}", map,
                                      m_state.new_game() ? "a new game"
                                      : from_save        ? "a loaded save"
                                                         : "not a new game (the game says it is loading)"));
    }
    if (m_state.tick(now))
    {
        log_warn("intro", "the intro never reported its end; taking it as over");
    }
    log_phase(now);
}

void IntroWatch::log_phase(double now)
{
    if (m_state.phase() == m_logged)
    {
        return;
    }
    m_logged = m_state.phase();
    switch (m_logged)
    {
    case Phase::Running:
        m_started_at = now;
        log_info("intro", "the new-game intro is playing");
        break;
    case Phase::WakingUp:
        log_info("intro", m_started_at > 0 ? std::format("the intro cutscene ended after {:.0f} s; the player wakes up",
                                                         now - m_started_at)
                                           : std::string("the intro cutscene ended; the player wakes up"));
        break;
    case Phase::Done:
        log_info("intro", m_state.fresh(now) ? "the intro is over and the game has started"
                                             : "a new game without an intro has started");
        break;
    case Phase::None:
        break;
    }
}

} // namespace gsscoop::game
