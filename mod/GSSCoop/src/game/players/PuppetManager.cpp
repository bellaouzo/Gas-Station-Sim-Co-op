#include "PuppetManager.h"

#include "core/protocol/CustomerMessages.h"
#include "core/sync/PlayerStyles.h"
#include "game/customers/replicas/CustomerAnimState.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "PuppetLayout.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <iterator>
#include <Unreal/AActor.hpp>
#include <Unreal/FHitResult.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UFunction.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/World.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::AActor;
using RC::Unreal::FRotator;
using RC::Unreal::FVector;
using RC::Unreal::UClass;
using RC::Unreal::UObject;

constexpr double k_spawn_retry = 2.0;
constexpr double k_capsule_refresh = 1.0;
constexpr float k_tag_margin = 30.f;       // cm above the capsule top
constexpr float k_head_tag_margin = 40.f;  // cm above a seated driver's head bone
constexpr float k_cube_tag_height = 120.f; // the cube is 180 cm tall, centred on its location
constexpr float k_face_min_cm = 30.f;      // closer than this, facing a target would spin the puppet

} // namespace

bool PuppetManager::check_layout(std::string_view system)
{
    const bool own = game::check_layout(system, puppet::k_layout);
    const bool collision = PuppetCollision::check_layout(system);
    return check_anim_layout(system) && own && collision;
}

void PuppetManager::add(const core::PlayerInfo& player)
{
    auto& p = m_puppets[player.id];
    p.name = player.name;
    log_info("game", std::format("player {} '{}' joined", player.id, player.name));
}

void PuppetManager::remove(core::PlayerId id)
{
    const auto it = m_puppets.find(id);
    if (it == m_puppets.end())
    {
        return;
    }
    stand(it->second);
    destroy_actor(it->second.actor);
    log_info("game", std::format("player {} '{}' left", id, it->second.name));
    m_puppets.erase(it);
}

void PuppetManager::push(const core::PlayerTransform& transform, double now)
{
    // A transform can arrive before PlayerJoined on a lossy start; create the entry anyway.
    m_puppets[transform.id].interp.push(transform, now);
}

std::optional<core::Pose> PuppetManager::newest(core::PlayerId id) const
{
    const auto it = m_puppets.find(id);
    return it == m_puppets.end() ? std::nullopt : it->second.interp.newest();
}

void PuppetManager::set_style(core::PlayerId id, std::uint8_t body, std::optional<std::uint32_t> tint)
{
    const auto it = m_puppets.find(id);
    if (it == m_puppets.end())
    {
        return;
    }
    Puppet& p = it->second;
    if (p.body != body)
    {
        p.body = body;
        if (!p.look.empty())
        {
            log_info("game", std::format("player {} '{}' changed character to {}", id, p.name, core::body_name(body)));
            stand(p);
            destroy_actor(p.actor);
            p.look.clear();
            p.next_spawn_attempt = 0.0;
        }
    }
    if (p.tint != tint)
    {
        p.tint = tint;
        p.tinted = false;
    }
}

void PuppetManager::face(core::PlayerId id, std::optional<core::Vec3> target)
{
    if (auto it = m_puppets.find(id); it != m_puppets.end())
    {
        it->second.face = target;
    }
}

void PuppetManager::stand_at(core::PlayerId id, std::optional<core::Vec3> spot)
{
    auto it = m_puppets.find(id);
    if (it == m_puppets.end())
    {
        return;
    }
    auto& stand = it->second.stand;
    const bool same = stand.has_value() == spot.has_value() &&
                      (!spot || (stand->x == spot->x && stand->y == spot->y && stand->z == spot->z));
    if (!same)
    {
        stand = spot;
        it->second.last_time = -1.0; // the jump isn't a walk
    }
}

void PuppetManager::seat(core::PlayerId id, UObject* vehicle)
{
    if (auto it = m_puppets.find(id); it != m_puppets.end())
    {
        it->second.seat_wanted = vehicle ? RC::Unreal::FWeakObjectPtr(vehicle) : RC::Unreal::FWeakObjectPtr();
    }
}

void PuppetManager::ride(core::PlayerId id, UObject* vehicle, const core::Vec3& spot)
{
    if (auto it = m_puppets.find(id); it != m_puppets.end())
    {
        it->second.ride_wanted = vehicle ? RC::Unreal::FWeakObjectPtr(vehicle) : RC::Unreal::FWeakObjectPtr();
        it->second.ride_spot = spot;
    }
}

void PuppetManager::update_collision(UObject* actor, core::PlayerId id, Puppet& p, const core::Vec3& at,
                                     const std::optional<core::Capsule>& player)
{
    // A driver's puppet that couldn't be seated stands inside the vehicle.
    if (p.seat_wanted.Get())
    {
        p.collision.off(actor);
    }
    else if (p.collision.follow(actor, at, p.half_height, player))
    {
        log_verbose("game", std::format("player {}'s puppet {}", id,
                                        p.collision.blocking() ? "blocks you" : "is inside you; you pass until apart"));
    }
}

void PuppetManager::stand(Puppet& p)
{
    if (p.sitting)
    {
        stand_up(p.actor.Get(), p.seated);
        p.sitting = false;
    }
}

bool PuppetManager::update_ride(UObject* actor, core::PlayerId id, Puppet& p)
{
    UObject* want = p.character && !p.seat_wanted.Get() ? p.ride_wanted.Get() : nullptr;
    const core::Vec3& spot = p.ride_spot;
    const bool moved = p.riding.spot.x != spot.x || p.riding.spot.y != spot.y || p.riding.spot.z != spot.z;
    if (p.riding.on() && (!want || p.riding.vehicle.Get() != want || moved))
    {
        get_off(p.riding, std::nullopt);
        p.last_time = -1.0;
        log_info("game", std::format("player {} got off; their character walks again", id));
    }
    if (want && !p.riding.on() && p.ride_failed.Get() != want)
    {
        const bool on = get_on(actor, want, spot, true, p.riding);
        p.ride_failed = on ? RC::Unreal::FWeakObjectPtr() : RC::Unreal::FWeakObjectPtr(want);
        log_info("game", std::format("player {} rides along on {}{}", id, narrow(want->GetName()),
                                     on ? "" : "; could not put their character on it"));
    }
    return p.riding.on();
}

bool PuppetManager::update_seat(UObject* actor, core::PlayerId id, Puppet& p)
{
    UObject* want = p.character ? p.seat_wanted.Get() : nullptr;
    if (p.sitting && (!want || p.seated.vehicle.Get() != want))
    {
        stand(p);
        p.last_time = -1.0;
        log_info("game", std::format("player {} got out; their character stands again", id));
    }
    if (want && !p.sitting && p.seat_failed.Get() != want)
    {
        p.sitting = sit_in(actor, want, p.seated);
        p.seat_failed = p.sitting ? RC::Unreal::FWeakObjectPtr() : RC::Unreal::FWeakObjectPtr(want);
        log_info("game", std::format("player {} is driving; {}", id,
                                     p.sitting ? "the vehicle shows its own driver"
                                               : "could not hide their character, it stays where they got in"));
    }
    return p.sitting;
}

void PuppetManager::clear()
{
    for (auto& [id, p] : m_puppets)
    {
        stand(p);
        destroy_actor(p.actor);
    }
    m_puppets.clear();
    m_looks.clear();
}

void PuppetManager::install(HookRegistry& hooks)
{
    // A save asks every AI human this once and leaves the graffiti NPC out; a puppet answers yes too.
    hooks.post("/Game/Blueprints/AICharacters/AIHumanBase_BP.AIHumanBase_BP_C:IsDennisClass_Helper", "game",
               [this](HookCall& call) {
                   if (is_puppet(call.self()) && call.set_return(true) && !std::exchange(m_save_skip_logged, true))
                   {
                       log_info("game", "leaving player characters out of the save");
                   }
               });
}

bool PuppetManager::is_puppet(const UObject* actor) const
{
    if (!actor)
    {
        return false;
    }
    for (const auto& [id, p] : m_puppets)
    {
        if (p.actor.Get() == actor)
        {
            return true;
        }
    }
    return false;
}

UObject* PuppetManager::character(core::PlayerId id) const
{
    const auto it = m_puppets.find(id);
    if (it == m_puppets.end() || !it->second.character)
    {
        return nullptr;
    }
    UObject* actor = it->second.actor.Get();
    return actor && !actor->IsUnreachable() ? actor : nullptr;
}

UObject* PuppetManager::actor(core::PlayerId id) const
{
    const auto it = m_puppets.find(id);
    UObject* actor = it == m_puppets.end() ? nullptr : it->second.actor.Get();
    return actor && !actor->IsUnreachable() ? actor : nullptr;
}

std::vector<NameTag> PuppetManager::name_tags() const
{
    std::vector<NameTag> tags;
    for (const auto& [id, p] : m_puppets)
    {
        auto* actor = static_cast<AActor*>(p.actor.Get());
        if (!actor || p.name.empty())
        {
            continue;
        }
        if (const auto head = p.sitting ? driver_head(p.seated) : std::nullopt)
        {
            tags.push_back({head->x, head->y, head->z + k_head_tag_margin, p.name, id});
            continue;
        }
        const auto loc = actor->K2_GetActorLocation();
        const float above = p.character && p.half_height > 0.f ? p.half_height + k_tag_margin : k_cube_tag_height;
        tags.push_back({static_cast<float>(loc.X()), static_cast<float>(loc.Y()), static_cast<float>(loc.Z()) + above,
                        p.name, id});
    }
    return tags;
}

std::optional<core::Capsule> PuppetManager::local_capsule(UObject* pawn, double now)
{
    if (!pawn)
    {
        return std::nullopt;
    }
    if (!m_capsule || m_capsule_pawn.Get() != pawn || now - m_capsule_read >= k_capsule_refresh)
    {
        m_capsule = pawn_capsule(pawn);
        m_capsule_pawn = RC::Unreal::FWeakObjectPtr(pawn);
        m_capsule_read = now;
        return m_capsule;
    }
    m_capsule->centre = actor_location(pawn);
    return m_capsule;
}

void PuppetManager::update(RC::Unreal::UWorld* world, UObject* local_pawn, double now)
{
    if (!world)
    {
        return;
    }
    m_looks.warm(m_spawner, now);
    // Every player has the same pawn class, so the local capsule says how high a remote one's centre is.
    const auto player = local_capsule(local_pawn, now);
    const float player_half = player ? player->half_height : 0.f;
    for (auto& [id, p] : m_puppets)
    {
        auto pose = p.interp.sample(now);
        if (!pose)
        {
            continue; // no transform yet
        }
        UObject* actor = p.actor.Get();
        if (!actor)
        {
            if (now < p.next_spawn_attempt)
            {
                continue;
            }
            p.next_spawn_attempt = now + k_spawn_retry;
            actor = spawn(world, id, p, *pose, now);
            if (!actor)
            {
                continue;
            }
        }
        if (!p.tinted)
        {
            apply_tint(actor, id, p);
        }
        if (update_ride(actor, id, p))
        {
            p.collision.off(actor);
            continue;
        }
        if (update_seat(actor, id, p))
        {
            p.collision.off(actor);
            continue;
        }
        pose->rot.pitch = 0.f; // the pawn turns with yaw only; pitch is the camera
        pose->rot.roll = 0.f;
        if (p.stand)
        {
            pose->pos.x = p.stand->x;
            pose->pos.y = p.stand->y;
        }
        if (p.face)
        {
            const float dx = p.face->x - pose->pos.x, dy = p.face->y - pose->pos.y;
            if (dx * dx + dy * dy > k_face_min_cm * k_face_min_cm)
            {
                pose->rot.yaw = std::atan2(dy, dx) * 57.29578f;
            }
        }
        if (p.character && player_half > 0.f && p.half_height > 0.f)
        {
            pose->pos.z += p.half_height - player_half; // same feet height
        }
        place_actor(actor, *pose);
        if (p.character)
        {
            update_collision(actor, id, p, pose->pos, player);
            animate(actor, p, *pose, now);
        }
    }
}

} // namespace gsscoop::game
