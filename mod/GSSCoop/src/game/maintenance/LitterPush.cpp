// The part of LitterShare that shares where a broom knocks a piece of trash.
#include "core/protocol/LitterMessages.h"
#include "game/engine/ActorRead.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/items/ItemShare.h"
#include "game/PlayerActions.h"
#include "LitterShare.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "litter";
// Broom_BP_C calls it on a piece its OverlapBox touches that isn't simulating already.
constexpr const char* k_activate_physics = "/Script/GSS2.Product:ActivatePhysicsOnObjectForFewSeconds";

std::string where(const core::Vec3& v)
{
    return std::format("({:.0f}, {:.0f}, {:.0f})", v.x, v.y, v.z);
}

core::Pose pose_of(UObject* actor)
{
    core::Pose pose;
    read_pose(actor, pose.pos, pose.rot);
    return pose;
}

} // namespace

void LitterShare::install(HookRegistry& hooks)
{
    m_actions.handle(core::k_action_litter_clean,
                     [this](core::PlayerId from, core::NetId id, auto) { return on_clean(from, id); });
    hooks.post(k_activate_physics, k_system, [this](HookCall& call) { on_physics(call.self()); });
}

void LitterShare::on_left(SyncContext&, core::PlayerId id)
{
    m_pushes.forget_player(id);
}

void LitterShare::forget(core::NetId id)
{
    m_pushes.forget(id);
    m_table.remove(id);
}

void LitterShare::on_physics(UObject* actor)
{
    if (!m_running || !live_actor(actor))
    {
        return;
    }
    // A new piece is still a stranger and gets named where it comes to rest.
    const core::NetId id = m_table.id_of(handle_of(actor));
    if (id == core::k_no_entity || m_items.moving(actor))
    {
        return;
    }
    if (!m_pushes.pushing(id))
    {
        log_info(k_system, std::format("{} {} was knocked about here; sending where it goes",
                                       short_class_name(class_path(actor)), id));
    }
    m_pushes.start(id, m_now, pose_of(actor));
}

void LitterShare::send_pushes(SyncContext& ctx)
{
    if (m_push_send.waiting(ctx.now))
    {
        return;
    }
    m_push_send.wait(ctx.now);
    for (const core::NetId id : m_pushes.pushed())
    {
        const auto handle = m_table.handle_of(id);
        UObject* actor = handle ? m_actors.actor(*handle) : nullptr;
        if (!actor || m_items.moving(actor))
        {
            m_pushes.drop(id);
            continue;
        }
        const core::Pose pose = pose_of(actor);
        const auto send = m_pushes.sample(id, ctx.now, pose, m_local);
        if (!send)
        {
            continue;
        }
        if (host())
        {
            ctx.out.broadcast(send->msg, send->channel);
        }
        else
        {
            ctx.out.to_host(send->msg, send->channel);
        }
        if (send->msg.rest)
        {
            m_table.move(id, pose.pos, pose.rot);
            ++m_pushed;
            log_info(k_system,
                     std::format("{} {} came to rest at {} after a push; {}", short_class_name(class_path(actor)), id,
                                 where(pose.pos), host() ? "sent to everyone" : "sent to the host"));
        }
    }
}

void LitterShare::on_push(SyncContext& ctx, core::PlayerId from, core::LitterPushMsg msg)
{
    if (host())
    {
        msg.sender = from;
    }
    const core::LitterRecord* record = m_running ? m_table.find(msg.id) : nullptr;
    if (!record || msg.sender == core::k_no_player)
    {
        return;
    }
    const std::string name = short_class_name(record->item_class);
    const auto handle = m_table.handle_of(msg.id);
    UObject* actor = handle ? m_actors.actor(*handle) : nullptr;
    if ((actor && m_items.moving(actor)) || !m_pushes.take(msg, ctx.now, host()))
    {
        return;
    }
    m_table.move(msg.id, msg.pos, msg.rot);
    if (actor)
    {
        m_pushes.glide(msg.id, ctx.now, pose_of(actor), core::Pose{msg.pos, msg.rot, {}});
    }
    if (host())
    {
        ctx.out.broadcast_except(from, msg, msg.rest ? core::Channel::Reliable : core::Channel::Unreliable);
    }
    if (msg.rest)
    {
        log_info(k_system, std::format("player {} pushed {} {} to {}; {}", msg.sender, name, msg.id, where(msg.pos),
                                       actor ? "moved here too" : "no copy here yet"));
    }
}

void LitterShare::glide_copies()
{
    for (const auto& [id, pose] : m_pushes.shown(m_now))
    {
        const auto handle = m_table.handle_of(id);
        if (UObject* actor = handle ? m_actors.actor(*handle) : nullptr)
        {
            place_actor(actor, pose);
        }
    }
}

} // namespace gsscoop::game
