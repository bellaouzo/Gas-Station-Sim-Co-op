#include "PalletCarry.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/players/PuppetManager.h"
#include "TruckParts.h"

#include <cmath>
#include <format>
#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "delivery";
constexpr std::uint8_t k_snap = 2;       // EAttachmentRule::SnapToTarget
constexpr std::uint8_t k_keep_world = 1; // EAttachmentRule::KeepWorld
constexpr std::uint8_t k_movable = 2;    // EComponentMobility::Movable
constexpr float k_deg = 3.14159265f / 180.f;
constexpr core::Vec3 k_default_offset{100.f, 0.f, 0.f};

UObject* pallet_mesh(UObject* pallet)
{
    return field_object(field_object(pallet, STR("StaticMeshComponent")), STR("StaticMesh"));
}

UObject* load_mesh(const std::string& path)
{
    const std::wstring wide = widen(path);
    if (auto* mesh = find_object_as<UObject>(wide.c_str()))
    {
        return mesh;
    }
    UObject* kismet = find_object_as<UObject>(STR("/Script/Engine.Default__KismetSystemLibrary"));
    FunctionCall load(kismet, STR("LoadAsset_Blocking"));
    if (load.set<RawSoftPtr>("Asset", soft_ptr(wide)) && load.invoke())
    {
        return load.get<UObject*>("ReturnValue").value_or(nullptr);
    }
    return nullptr;
}

float wrap_degrees(float deg)
{
    deg = std::fmod(deg, 360.f);
    return deg > 180.f ? deg - 360.f : deg < -180.f ? deg + 360.f : deg;
}

bool near_enough(const core::Vec3& v)
{
    constexpr float k_reach = 500.f;
    return std::abs(v.x) <= k_reach && std::abs(v.y) <= k_reach && std::abs(v.z) <= k_reach;
}

// No collision and no game logic: it only has to look like the pallet.
UObject* spawn_copy(UWorld* world, const std::string& mesh_path)
{
    auto* cls = find_object_as<UClass>(STR("/Script/Engine.StaticMeshActor"));
    UObject* mesh = mesh_path.empty() ? nullptr : load_mesh(mesh_path);
    if (!world || !cls || !mesh)
    {
        return nullptr;
    }
    const FVector loc(0.f, 0.f, 0.f);
    const FRotator rot(0.f, 0.f, 0.f);
    AActor* actor = world->SpawnActor(cls, &loc, &rot);
    if (!actor)
    {
        return nullptr;
    }
    actor->SetActorEnableCollision(false);
    if (UObject* comp = field_object(actor, STR("StaticMeshComponent")))
    {
        FunctionCall mobility(comp, STR("SetMobility"));
        if (mobility.set<std::uint8_t>("NewMobility", k_movable))
        {
            mobility.invoke();
        }
        FunctionCall set_mesh(comp, STR("SetStaticMesh"));
        if (set_mesh.set<UObject*>("NewMesh", mesh))
        {
            set_mesh.invoke();
        }
    }
    return actor;
}

void attach(UObject* actor, UObject* puppet)
{
    FunctionCall call(actor, STR("K2_AttachToActor"));
    if (call.set<UObject*>("ParentActor", puppet) && call.set<std::uint8_t>("LocationRule", k_snap) &&
        call.set<std::uint8_t>("RotationRule", k_snap) && call.set<std::uint8_t>("ScaleRule", k_keep_world))
    {
        call.invoke();
    }
}

void place_relative(UObject* actor, const core::PalletCarryMsg& state)
{
    FunctionCall location(actor, STR("K2_SetActorRelativeLocation"));
    if (location.set<core::Vec3>("NewRelativeLocation", near_enough(state.offset) ? state.offset : k_default_offset) &&
        location.set<bool>("bTeleport", true))
    {
        location.invoke();
    }
    FunctionCall rotation(actor, STR("K2_SetActorRelativeRotation"));
    if (rotation.set<core::Rot3>("NewRelativeRotation", core::Rot3{0.f, state.yaw, 0.f}) &&
        rotation.set<bool>("bTeleport", true))
    {
        rotation.invoke();
    }
}

} // namespace

void PalletCarry::routes(SyncRouter& router)
{
    router.on<core::PalletCarryMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::PalletCarryMsg& m) { on_carry(ctx, from, m); });
}

void PalletCarry::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
}

void PalletCarry::stop()
{
    for (auto& [id, copy] : m_copies)
    {
        destroy_actor(copy.actor);
    }
    m_copies.clear();
    m_board.clear();
    m_relay.clear();
    m_newest.clear();
    m_reporter.reset();
    m_local = {};
    m_local_pallet = FWeakObjectPtr();
    m_logged_carrying = false;
    m_running = false;
}

void PalletCarry::update(UWorld* world, UObject* local_pawn, double)
{
    if (!m_running)
    {
        return;
    }
    read_local(local_pawn);
    for (auto& [id, copy] : m_copies)
    {
        show(world, id, copy);
    }
}

// The pallet hangs from the camera, so its offset is taken in the pawn's facing, which is what the puppet
// turns with.
void PalletCarry::read_local(UObject* pawn)
{
    UObject* pallet = held_actor(pawn);
    if (!pallet || !is_a(pallet, L"LiftBox_C"))
    {
        m_local = {};
        m_local_pallet = FWeakObjectPtr();
        return;
    }
    if (m_local_pallet.Get() != pallet)
    {
        m_local_pallet = FWeakObjectPtr(pallet);
        UObject* mesh = pallet_mesh(pallet);
        m_local.mesh = mesh ? narrow(mesh->GetPathName()) : std::string{};
    }
    core::Vec3 at;
    core::Vec3 from;
    core::Rot3 turn;
    core::Rot3 facing;
    read_pose(pallet, at, turn);
    read_pose(pawn, from, facing);
    const float c = std::cos(facing.yaw * k_deg);
    const float s = std::sin(facing.yaw * k_deg);
    const float dx = at.x - from.x;
    const float dy = at.y - from.y;
    m_local.carrying = true;
    m_local.offset = {dx * c + dy * s, dy * c - dx * s, at.z - from.z};
    m_local.yaw = wrap_degrees(turn.yaw - facing.yaw);
    if (!near_enough(m_local.offset))
    {
        m_local.offset = k_default_offset;
    }
}

void PalletCarry::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        return;
    }
    send_local(ctx);
    if (ctx.role != core::Role::Host)
    {
        return;
    }
    // A player's last move was passed on unreliable; the others get where it ended once more.
    for (const core::PlayerId player : m_relay.settled(ctx.now))
    {
        if (const core::PalletCarryMsg* last = m_board.find(player))
        {
            ctx.out.broadcast_except(player, *last, core::Channel::Reliable);
        }
    }
}

void PalletCarry::send_local(SyncContext& ctx)
{
    auto msg = m_reporter.next(m_local, ctx.now);
    if (!msg)
    {
        return;
    }
    if (msg->carrying != m_logged_carrying)
    {
        m_logged_carrying = msg->carrying;
        log_info(k_system, msg->carrying ? std::format("this player carries a pallet ({})", msg->mesh)
                                         : std::string("this player no longer carries a pallet"));
    }
    if (ctx.role != core::Role::Host)
    {
        ctx.out.to_host(std::move(*msg), m_reporter.channel());
        return;
    }
    msg->sender = ctx.session.local_id();
    m_board.set(msg->sender, *msg);
    ctx.out.broadcast(std::move(*msg), m_reporter.channel());
}

void PalletCarry::on_carry(SyncContext& ctx, core::PlayerId from, const core::PalletCarryMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const core::PlayerId who = ctx.role == core::Role::Host ? from : msg.sender;
    // A move sent just before its player left can land after the leave, and must not bring the copy back.
    if (who == core::k_no_player || who == ctx.session.local_id() || !ctx.session.has_player(who) ||
        !m_newest.newer(who, msg.seq))
    {
        return;
    }
    if (ctx.role == core::Role::Host)
    {
        core::PalletCarryMsg relay = msg;
        relay.sender = from;
        const core::PalletCarryMsg* had = m_board.find(from);
        const bool event = !msg.carrying || !had || core::carry_event(*had, relay);
        const core::Channel channel = event ? m_relay.event(from) : m_relay.moving(from, ctx.now);
        m_board.set(from, relay);
        ctx.out.broadcast_except(from, relay, channel);
    }
    if (!msg.carrying)
    {
        if (m_copies.contains(who))
        {
            log_info(k_system, std::format("player {} put the pallet down", who));
        }
        remove(who);
        return;
    }
    Copy& copy = m_copies[who];
    if (!copy.state.carrying)
    {
        log_info(k_system, std::format("player {} carries a pallet ({})", who, msg.mesh));
    }
    if (copy.state.mesh != msg.mesh)
    {
        destroy_actor(copy.actor);
        copy.failed = false;
    }
    copy.state = msg;
    copy.placed = false;
}

void PalletCarry::show(UWorld* world, core::PlayerId id, Copy& copy)
{
    UObject* puppet = m_puppets.actor(id);
    if (!puppet)
    {
        destroy_actor(copy.actor); // shown again once the puppet is back
        return;
    }
    UObject* actor = copy.actor.Get();
    if (!actor)
    {
        if (copy.failed)
        {
            return;
        }
        actor = spawn_copy(world, copy.state.mesh);
        if (!actor)
        {
            copy.failed = true;
            log_warn(k_system,
                     std::format("could not show player {}'s pallet: mesh '{}' not found", id, copy.state.mesh));
            return;
        }
        copy.actor = FWeakObjectPtr(actor);
        copy.puppet = FWeakObjectPtr();
    }
    if (copy.puppet.Get() != puppet)
    {
        attach(actor, puppet);
        copy.puppet = FWeakObjectPtr(puppet);
        copy.placed = false;
    }
    if (!copy.placed)
    {
        place_relative(actor, copy.state);
        copy.placed = true;
    }
}

void PalletCarry::on_join(SyncContext& ctx, core::PlayerId id)
{
    for (const auto& msg : m_board.snapshot())
    {
        ctx.out.to_player(id, msg);
    }
}

void PalletCarry::on_left(SyncContext&, core::PlayerId id)
{
    m_board.remove(id);
    m_relay.forget(id);
    m_newest.forget(id);
    remove(id);
}

void PalletCarry::remove(core::PlayerId id)
{
    const auto it = m_copies.find(id);
    if (it != m_copies.end())
    {
        destroy_actor(it->second.actor);
        m_copies.erase(it);
    }
}

} // namespace gsscoop::game
