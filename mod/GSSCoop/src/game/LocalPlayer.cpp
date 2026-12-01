#include "LocalPlayer.h"

#include "Log.h"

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

constexpr double k_search_interval = 1.0;

bool is_local_controller(UObject* pc)
{
    if (!pc || pc->HasAnyFlags(RC::Unreal::RF_ClassDefaultObject) || pc->IsUnreachable())
    {
        return false;
    }
    // Only a local controller owns a Player (ULocalPlayer); remote ones on a server do not.
    auto** player = pc->GetValuePtrByPropertyNameInChain<UObject*>(STR("Player"));
    return player && *player;
}

std::string narrow(const RC::StringType& s)
{
    std::string out;
    out.reserve(s.size());
    for (const auto ch : s)
    {
        out.push_back(ch < 128 ? static_cast<char>(ch) : '?');
    }
    return out;
}

} // namespace

UObject* LocalPlayer::controller(double now)
{
    if (UObject* cached = m_controller.Get(); cached && is_local_controller(cached))
    {
        return cached;
    }
    if (now < m_next_search)
    {
        return nullptr;
    }
    m_next_search = now + k_search_interval;
    m_has_prev = false;

    std::vector<UObject*> found;
    RC::Unreal::UObjectGlobals::FindAllOf(STR("PlayerController"), found);
    for (UObject* pc : found)
    {
        if (is_local_controller(pc))
        {
            m_controller = RC::Unreal::FWeakObjectPtr(pc);
            log_verbose("game", "local controller: " + narrow(pc->GetFullName()));
            return pc;
        }
    }
    m_controller = RC::Unreal::FWeakObjectPtr();
    return nullptr;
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

std::optional<core::Pose> LocalPlayer::sample(double now)
{
    UObject* pc = controller(now);
    if (!pc)
    {
        return std::nullopt;
    }
    auto** pawn_ptr = pc->GetValuePtrByPropertyNameInChain<UObject*>(STR("Pawn"));
    if (!pawn_ptr || !*pawn_ptr || (*pawn_ptr)->IsUnreachable())
    {
        m_has_prev = false;
        return std::nullopt;
    }
    auto* pawn = static_cast<AActor*>(*pawn_ptr);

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

} // namespace gsscoop::game
