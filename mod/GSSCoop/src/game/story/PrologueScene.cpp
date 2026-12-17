#include "PrologueScene.h"

#include "core/ScopedSet.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/players/LocalPlayer.h"
#include "PhoneCalls.h"

#include <cstdint>
#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "quests";
constexpr const char* k_q32_objective =
    "/Game/Quests/MainQuestLine/Quest_32_PhoneCall3/MainGame_Q_32_O_01_PhoneCall3.MainGame_Q_32_O_01_PhoneCall3_C";
constexpr const char* k_fade_mix = "/Game/Audio/EffectsAndSubmixes/FadeSoundtrack.FadeSoundtrack";

constexpr std::uint8_t k_walking = 0;    // EPlayerState::Walk
constexpr std::uint8_t k_normal = 0;     // ECharacterState::NORMAL
constexpr std::uint8_t k_cinematic = 22; // ECharacterState::CINEMATIC

// AGSSPlayerCharacter
const Prop<std::uint8_t> k_player_state{L"CharacterState"};
const Prop<std::uint8_t> k_minigame_state{L"CharacterMinigameState"};
const Prop<bool> k_reading{L"bInTutorialReading"};
const Prop<bool> k_prevent_move{L"bPreventCharacterMovement"};
const Prop<bool> k_prevent_camera{L"bPreventCameraMovement"};

UObject* gameplay_statics()
{
    return find_object_as<UObject>(STR("/Script/Engine.Default__GameplayStatics"));
}

bool sound_mix(const wchar_t* function, UObject* context)
{
    UObject* mix = find_or_load_object(k_fade_mix);
    FunctionCall call(gameplay_statics(), function);
    return mix && call.set<UObject*>("WorldContextObject", context) && call.set<UObject*>("InSoundMixModifier", mix) &&
           call.invoke();
}

UObject* animation_manager(UObject* pawn)
{
    auto* cls = find_object_as<UClass>(STR("/Script/GSS2.PlayerAnimationManagerBase"));
    FunctionCall get(pawn, STR("GetComponentByClass"));
    if (!cls || !get.set<UObject*>("ComponentClass", cls) || !get.invoke())
    {
        return nullptr;
    }
    return get.get<UObject*>("ReturnValue").value_or(nullptr);
}

bool set_flag(UObject* pawn, const wchar_t* setter, bool value)
{
    FunctionCall call(pawn, setter);
    return call.set<bool>("bNewValue", value) && call.invoke();
}

bool is_character(UObject* pawn)
{
    return pawn && is_a(pawn, L"GSSPlayerCharacter");
}

} // namespace

void PrologueScene::reset()
{
    m_plan.reset();
    m_quests.reset();
    m_spot.reset();
    m_calling = false;
    m_logged_busy = false;
}

bool PrologueScene::started(double now)
{
    if (m_calling)
    {
        return false;
    }
    m_plan.started_here(now);
    log_info(k_system, "the prologue scene started for this player; the other players get it too");
    return true;
}

std::optional<core::Pose> PrologueScene::player_pose(UObject* manager) const
{
    FunctionCall owner(manager, STR("GetOwner"));
    UObject* pawn = owner.invoke() ? owner.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    if (!is_character(pawn))
    {
        return std::nullopt;
    }
    core::Pose pose;
    read_pose(pawn, pose.pos, pose.rot);
    pose.rot.pitch = 0;
    pose.rot.roll = 0;
    return pose;
}

void PrologueScene::request(double now, std::optional<core::Pose> spot)
{
    if (m_plan.requested(now))
    {
        m_spot = spot;
        log_info(k_system, "another player started the prologue scene; it plays here once this player is free");
    }
}

bool PrologueScene::stale_finish(UObject* objective, double now)
{
    if (!objective || !m_quests.finished(class_path(objective), now))
    {
        return false;
    }
    log_info(k_system, "skipped a second finish of quest 32 (MainGame_Q_32_O_01_PhoneCall3) after its scene");
    return true;
}

void PrologueScene::update(UObject* pawn, bool host, double now)
{
    if (m_plan.pending())
    {
        switch (m_plan.step(player_free(pawn), now))
        {
        case core::SceneStep::Play:
            if (!play(pawn, now))
            {
                give_up(host, now);
            }
            break;
        case core::SceneStep::GiveUp:
            give_up(host, now);
            break;
        case core::SceneStep::Wait:
            if (!m_logged_busy)
            {
                m_logged_busy = true;
                log_info(k_system, "the prologue scene waits until this player is on foot and out of menus");
            }
            break;
        }
    }
    if (m_plan.unlock_due(now))
    {
        unlock(pawn);
    }
}

bool PrologueScene::player_free(UObject* pawn) const
{
    return is_character(pawn) && k_player_state.get(pawn) == k_walking && k_minigame_state.get(pawn) == k_normal &&
           k_reading.get(pawn) == false;
}

bool PrologueScene::play(UObject* pawn, double now)
{
    UObject* manager = animation_manager(pawn);
    if (!manager)
    {
        if (!m_logged_failure)
        {
            m_logged_failure = true;
            log_error(k_system, "the player has no PlayerAnimationManagerBase; the prologue scene can't play here");
        }
        return false;
    }
    if (m_spot && place_character(pawn, find_local_controller(), *m_spot))
    {
        log_info(k_system,
                 std::format("moved this player beside where the prologue scene started ({:.0f}, {:.0f}, {:.0f})",
                             m_spot->pos.x, m_spot->pos.y, m_spot->pos.z));
    }
    else if (m_spot)
    {
        log_warn(k_system, "could not move this player to where the prologue scene started; it plays here");
    }
    m_spot.reset();
    // What BikerTrigger_C does before PrologueEnd: the ring and the soundtrack fade, and the player stops.
    m_phone.stop_ringing(now);
    sound_mix(STR("PushSoundMixModifier"), pawn);
    FunctionCall stop(field_object(pawn, STR("CharacterMovement")), STR("StopMovementImmediately"));
    stop.invoke();
    core::ScopedSet calling(m_calling, true);
    FunctionCall prologue(manager, STR("PrologueEnd"));
    const bool played = prologue.invoke();
    calling.restore();
    log_info(k_system, played ? "played another player's prologue scene here" : "PrologueEnd could not be called");
    return played;
}

void PrologueScene::give_up(bool host, double now)
{
    m_phone.stop_ringing(now);
    log_warn(k_system, "the prologue scene was skipped here: this player stayed busy, or it could not play");
    if (!host)
    {
        return;
    }
    for (const Quests::Live& live : m_quests.read(now))
    {
        if (live.objective && class_path(live.objective) == k_q32_objective && Quests::finish(live.objective))
        {
            log_info(k_system, "finished quest 32 here without its scene");
        }
    }
}

void PrologueScene::unlock(UObject* pawn)
{
    if (!is_character(pawn))
    {
        return;
    }
    const auto state = k_minigame_state.get(pawn);
    const bool prevented = k_prevent_move.get(pawn) == true || k_prevent_camera.get(pawn) == true;
    if (state != k_cinematic && !(state == k_normal && prevented))
    {
        log_verbose(k_system, "the prologue scene let the player go");
        return;
    }
    set_flag(pawn, STR("SetPreventCameraMovement"), false);
    set_flag(pawn, STR("SetPreventCharacterMovement"), false);
    if (state == k_cinematic)
    {
        FunctionCall normal(pawn, STR("SetCharacterState"));
        if (normal.set<std::uint8_t>("NewState", k_normal))
        {
            normal.invoke();
        }
    }
    auto* library =
        find_object_as<UObject>(STR("/Game/Blueprints/Library_BP/WidgetLibary_BP.Default__WidgetLibary_BP_C"));
    FunctionCall show_ui(library, STR("UnHIdeUI"));
    if (show_ui.set<UObject*>("WorldContextObject", pawn) && show_ui.set<UObject*>("__WorldContext", pawn))
    {
        show_ui.invoke();
    }
    FunctionCall input(pawn, STR("EnableInput"));
    if (input.set<UObject*>("PlayerController", find_local_controller()))
    {
        input.invoke();
    }
    if (!m_plan.ended())
    {
        sound_mix(STR("PopSoundMixModifier"), pawn);
    }
    log_warn(k_system, std::format("the prologue scene still held the player (state {}); let them go",
                                   static_cast<int>(state.value_or(0))));
}

std::string PrologueScene::describe() const
{
    if (m_plan.pending())
    {
        return "prologue scene waiting for this player";
    }
    if (m_plan.given_up())
    {
        return "prologue scene skipped here";
    }
    return m_plan.played() ? (m_plan.ended() ? "prologue scene played" : "prologue scene playing") : std::string{};
}

} // namespace gsscoop::game
