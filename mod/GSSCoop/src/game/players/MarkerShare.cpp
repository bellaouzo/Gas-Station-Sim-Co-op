#include "MarkerShare.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/ReplicaSpawn.h"
#include "LocalPlayer.h"
#include "LookTrace.h"
#include "PuppetManager.h"

#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;
using core::MarkerKind;

constexpr const char* k_system = "players";
constexpr const char* k_sound =
    "/Game/Audio/SFX/OBJECTIVE_SWITCH/GSS_UI_OBJECTIVE_SWITCH_SFX_001.GSS_UI_OBJECTIVE_SWITCH_SFX_001";
constexpr float k_volume = 0.8f;
constexpr int k_max_attach_depth = 3;

std::string describe(MarkerKind kind, const std::string& detail, const core::Vec3& at)
{
    const std::string label = core::marker_label(kind, detail);
    return std::format("{} at ({:.0f}, {:.0f}, {:.0f})", label.empty() ? std::string("a spot") : label, at.x, at.y,
                       at.z);
}

bool is_person(MarkerKind kind)
{
    return kind == MarkerKind::Customer || kind == MarkerKind::Worker;
}

} // namespace

void MarkerShare::routes(SyncRouter& router)
{
    router.on<core::PlayerMarkerMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::PlayerMarkerMsg& m) { on_marker(ctx, from, m); });
    router.on<core::MarkerClearMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::MarkerClearMsg& m) { on_clear(ctx, from, m); });
}

void MarkerShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_local = ctx.session.local_id();
}

void MarkerShare::stop()
{
    m_board.reset();
    m_send_gate.reset();
    m_host_gate.reset();
    m_out.clear();
    m_wanted = false;
    m_sound_due = false;
    m_local = core::k_no_player;
    m_running = false;
}

void MarkerShare::update(UWorld*, UObject* pawn, double now)
{
    if (!m_running)
    {
        m_wanted = false;
        return;
    }
    if (std::exchange(m_wanted, false))
    {
        mark(pawn, now);
    }
    if (std::exchange(m_sound_due, false) && pawn)
    {
        play_sound(pawn);
    }
}

void MarkerShare::mark(UObject* pawn, double now)
{
    UObject* controller = find_local_controller();
    if (!pawn || !controller || m_local == core::k_no_player || cursor_shown(controller))
    {
        log_verbose(k_system, "marker key: no player view to mark from");
        return;
    }
    if (!m_send_gate.allow(m_local, now))
    {
        log_verbose(k_system, "marker key: too soon after the last, not sent");
        return;
    }
    auto hit = look_trace(controller, pawn, core::k_marker_reach, LookChannel::Visibility);
    core::MarkerTarget target = hit ? target_of(hit->actor) : core::MarkerTarget{};
    if (const auto person = look_trace(controller, pawn, core::k_marker_reach, LookChannel::Camera);
        person && (!hit || person->distance < hit->distance))
    {
        if (core::MarkerTarget t = target_of(person->actor); is_person(t.kind))
        {
            hit = person;
            target = std::move(t);
        }
    }
    if (!hit)
    {
        if (m_board.clear(m_local))
        {
            m_out.push_back(std::nullopt);
            log_info(k_system, "this player took its marker away (nothing in reach)");
        }
        return;
    }
    const std::string on = hit->actor ? narrow(hit->actor->GetName()) : std::string("no actor");
    log_info(k_system, std::format("this player marks {} ({})", describe(target.kind, target.detail, hit->pos), on));
    m_board.place({m_local, hit->pos, target.kind, target.detail, now});
    m_out.push_back(core::PlayerMarkerMsg{core::k_no_player, hit->pos, target.kind, std::move(target.detail)});
    m_sound_due = true;
    ++m_placed;
}

// The hit actor, else what it is attached to: a car door or wheel says car.
core::MarkerTarget MarkerShare::target_of(UObject* actor) const
{
    core::MarkerTarget part;
    UObject* at = actor;
    for (int depth = 0; at && depth < k_max_attach_depth; ++depth, at = attach_parent(at))
    {
        if (m_puppets.is_puppet(at))
        {
            return {};
        }
        core::MarkerTarget t = core::marker_target(class_chain(at));
        if (t.kind == MarkerKind::CarPart && part.kind == MarkerKind::Spot)
        {
            part = std::move(t);
            continue;
        }
        if (t.kind != MarkerKind::Spot && t.kind != MarkerKind::CarPart)
        {
            return t;
        }
    }
    return part;
}

void MarkerShare::play_sound(UObject* pawn)
{
    if (m_sound_failed)
    {
        return;
    }
    UObject* sound = m_sound.Get();
    if (!sound)
    {
        sound = find_or_load_object(k_sound);
        m_sound = FWeakObjectPtr(sound);
    }
    FunctionCall call(find_object_as<UObject>(STR("/Script/Engine.Default__GameplayStatics")), STR("PlaySound2D"));
    if (!sound || !call.set<UObject*>("WorldContextObject", pawn) || !call.set<UObject*>("Sound", sound) ||
        !call.set<float>("VolumeMultiplier", k_volume) || !call.set<float>("PitchMultiplier", 1.0f) || !call.invoke())
    {
        m_sound_failed = true;
        log_warn(k_system, "can't play the marker sound; markers stay silent");
    }
}

void MarkerShare::tick(SyncContext& ctx)
{
    m_board.expire(ctx.now);
    if (!m_running)
    {
        m_out.clear();
        return;
    }
    m_local = ctx.session.local_id();
    const bool host = ctx.role == core::Role::Host;
    const auto send = [&](core::MessageRef msg) {
        if (host)
        {
            ctx.out.broadcast(msg);
        }
        else
        {
            ctx.out.to_host(msg);
        }
    };
    const core::PlayerId sender = host ? m_local : core::k_no_player;
    for (auto& mark : m_out)
    {
        if (!mark)
        {
            send(core::MarkerClearMsg{sender});
            continue;
        }
        mark->sender = sender;
        send(*mark);
    }
    m_out.clear();
}

bool MarkerShare::host_takes(SyncContext& ctx, core::PlayerId from, const core::PlayerMarkerMsg& msg)
{
    if (!m_host_gate.allow(from, ctx.now))
    {
        log_verbose(k_system, std::format("player {}'s marker came too soon after its last; not passed on", from));
        return false;
    }
    const auto pose = m_puppets.newest(from);
    if (pose && !core::marker_in_reach(pose->pos, msg.pos))
    {
        log_warn(k_system, std::format("player {}'s marker {} is out of its reach; not passed on", from,
                                       describe(msg.kind, msg.detail, msg.pos)));
        return false;
    }
    return true;
}

void MarkerShare::on_marker(SyncContext& ctx, core::PlayerId from, const core::PlayerMarkerMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const bool host = ctx.role == core::Role::Host;
    const core::PlayerId who = host ? from : msg.sender;
    if (who == core::k_no_player || who == ctx.session.local_id() || !ctx.session.has_player(who))
    {
        return;
    }
    if (host)
    {
        if (!host_takes(ctx, from, msg))
        {
            ++m_refused;
            return;
        }
        core::PlayerMarkerMsg relay = msg;
        relay.sender = from;
        ctx.out.broadcast_except(from, relay, core::Channel::Reliable);
    }
    log_info(k_system, std::format("player {} marks {}", who, describe(msg.kind, msg.detail, msg.pos)));
    m_board.place({who, msg.pos, msg.kind, msg.detail, ctx.now});
    m_sound_due = true;
    ++m_received;
}

void MarkerShare::on_clear(SyncContext& ctx, core::PlayerId from, const core::MarkerClearMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const bool host = ctx.role == core::Role::Host;
    const core::PlayerId who = host ? from : msg.sender;
    if (who == core::k_no_player || who == ctx.session.local_id() || !ctx.session.has_player(who))
    {
        return;
    }
    if (host)
    {
        ctx.out.broadcast_except(from, core::MarkerClearMsg{from}, core::Channel::Reliable);
    }
    if (m_board.clear(who))
    {
        log_info(k_system, std::format("player {} took its marker away", who));
    }
}

void MarkerShare::on_left(SyncContext&, core::PlayerId id)
{
    m_board.clear(id);
    m_host_gate.forget(id);
}

std::vector<MarkerTag> MarkerShare::markers(double now) const
{
    std::vector<MarkerTag> out;
    if (!m_running)
    {
        return out;
    }
    for (const core::Marker& m : m_board.active(now))
    {
        out.push_back(MarkerTag{m.pos.x, m.pos.y, m.pos.z, m.owner, core::marker_label(m.kind, m.detail),
                                core::MarkerBoard::alpha(m, now), static_cast<float>(now - m.placed_at)});
    }
    return out;
}

std::string MarkerShare::dump() const
{
    return std::format("markers: {} placed, {} from others, {} refused, {} on the board", m_placed, m_received,
                       m_refused, m_board.size());
}

} // namespace gsscoop::game
