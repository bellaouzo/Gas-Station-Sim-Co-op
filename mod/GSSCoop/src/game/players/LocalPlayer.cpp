#include "LocalPlayer.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/vehicles/PlayerVehicles.h"

#include <Unreal/AActor.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/World.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::AActor;
using RC::Unreal::UObject;

const Prop<UObject*> k_player{L"Player"};
const Prop<UObject*> k_pawn{L"Pawn"};
const Prop<UObject*> k_owning_game_instance{L"OwningGameInstance"};
const Prop<bool> k_game_loading{L"bIsGameLoading"};

bool is_local_controller(UObject* pc)
{
    if (!pc || pc->HasAnyFlags(RC::Unreal::RF_ClassDefaultObject) || pc->IsUnreachable())
    {
        return false;
    }
    // Only a local controller owns a Player (ULocalPlayer); remote ones on a server do not.
    UObject** player = k_player.ptr(pc);
    return player && *player;
}

} // namespace

UObject* find_local_controller()
{
    std::vector<UObject*> found;
    find_all_of(STR("PlayerController"), found);
    for (UObject* pc : found)
    {
        if (is_local_controller(pc))
        {
            return pc;
        }
    }
    return nullptr;
}

UObject* LocalPlayer::controller(double now)
{
    if (UObject* cached = m_controller.cached(); cached && !is_local_controller(cached))
    {
        m_controller.drop();
    }
    return m_controller.get(now, [this] {
        m_has_prev = false;
        UObject* pc = find_local_controller();
        if (pc)
        {
            log_verbose("game", "local controller: " + narrow(pc->GetFullName()));
        }
        return pc;
    });
}

RC::Unreal::UWorld* LocalPlayer::world(double now)
{
    UObject* pc = controller(now);
    return pc ? pc->GetWorld() : nullptr;
}

std::string LocalPlayer::map_name(double now)
{
    RC::Unreal::UWorld* w = world(now);
    return w ? narrow(w->GetName()) : std::string{};
}

UObject* LocalPlayer::pawn(double now)
{
    return k_pawn.object(controller(now));
}

UObject* LocalPlayer::character(double now)
{
    UObject* pawn = this->pawn(now);
    if (!is_player_vehicle(pawn))
    {
        return pawn;
    }
    UObject* walker = original_character(pawn);
    return walker ? walker : pawn;
}

std::optional<bool> LocalPlayer::game_loading(double now)
{
    RC::Unreal::UWorld* w = world(now);
    UObject** instance = k_owning_game_instance.ptr(w);
    return k_game_loading.get(instance ? *instance : nullptr);
}

std::optional<core::Pose> LocalPlayer::sample(double now)
{
    auto* pawn = static_cast<AActor*>(character(now));
    if (!pawn)
    {
        m_has_prev = false;
        return std::nullopt;
    }

    const auto loc = pawn->K2_GetActorLocation();
    const auto rot = pawn->K2_GetActorRotation();
    core::Pose pose;
    pose.pos = {static_cast<float>(loc.X()), static_cast<float>(loc.Y()), static_cast<float>(loc.Z())};
    pose.rot = {static_cast<float>(rot.GetPitch()), static_cast<float>(rot.GetYaw()),
                static_cast<float>(rot.GetRoll())};

    const double dt = now - m_prev_time;
    if (m_has_prev && dt > 0.0)
    {
        const auto inv = static_cast<float>(1.0 / dt);
        pose.vel = {(pose.pos.x - m_prev_pos.x) * inv, (pose.pos.y - m_prev_pos.y) * inv,
                    (pose.pos.z - m_prev_pos.z) * inv};
    }
    m_prev_pos = pose.pos;
    m_prev_time = now;
    m_has_prev = true;
    return pose;
}

bool place_character(UObject* pawn, UObject* controller, const core::Pose& pose)
{
    FunctionCall move(pawn, STR("K2_SetActorLocationAndRotation"));
    if (!move.set<core::Vec3>("NewLocation", pose.pos) || !move.set<core::Rot3>("NewRotation", {0, pose.rot.yaw, 0}) ||
        !move.set<bool>("bTeleport", true) || !move.invoke())
    {
        return false;
    }
    FunctionCall turn(controller, STR("SetControlRotation"));
    if (turn.set<core::Rot3>("NewRotation", pose.rot))
    {
        turn.invoke();
    }
    return true;
}

bool LocalPlayer::teleport(const core::Pose& pose, double now)
{
    UObject* pawn = character(now);
    if (!pawn || !place_character(pawn, controller(now), pose))
    {
        return false;
    }
    m_has_prev = false;
    return true;
}

} // namespace gsscoop::game
