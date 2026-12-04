#include "NozzleShare.h"

#include "StationLocks.h"
#include "core/Version.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"

#include <Unreal/AActor.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <format>
#include <string>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "nozzle";
constexpr double k_scan_interval = 2.0;
// The hose keeps simulating this long after the nozzle is back, so it can hang down again.
constexpr double k_settle_for = 2.0;

UObject* pistol_of(UObject* pump)
{
    return field_object(field_object(pump, STR("Pistolet")), STR("ChildActor"));
}

UObject* user_of(UObject* pistol)
{
    return field_object(pistol, STR("PistolUser"));
}

bool ask_bool(UObject* obj, const wchar_t* function, bool fallback)
{
    FunctionCall call(obj, function);
    return obj && call.invoke() ? call.get<bool>("ReturnValue").value_or(fallback) : fallback;
}

void set_collision(UObject* actor, bool on)
{
    static_cast<AActor*>(actor)->SetActorEnableCollision(on);
}

std::string name_of(UObject* obj)
{
    return obj ? narrow(obj->GetName()) : std::string{"a pump"};
}

// The pump's FuelCable ends at the nozzle through SetAttachEndTo, which the pump's Blueprint calls.
// If it is not tied to the nozzle here, a moved nozzle would leave its hose behind.
void tie_hose(UObject* cable, UObject* pistol, UObject* pump)
{
    // AttachEndTo is an FComponentReference, whose first member is OtherActor.
    auto** other = cable->GetValuePtrByPropertyNameInChain<UObject*>(STR("AttachEndTo"));
    UObject* tied_to = other ? *other : nullptr;
    if (tied_to == pistol)
    {
        return;
    }
    FunctionCall tie(cable, STR("SetAttachEndTo"));
    const bool done = tie.set<UObject*>("Actor", pistol) &&
                      tie.set<FName>("ComponentProperty", FName(STR("PistolCableLocation"), FNAME_Add)) &&
                      tie.invoke();
    log_info(k_system, std::format("the hose of {} ended at {}; {}", name_of(pump),
                                   tied_to ? narrow(tied_to->GetName()) : "its pump",
                                   done ? "tied it to the nozzle" : "could not tie it to the nozzle"));
}

} // namespace

void NozzleShare::routes(SyncRouter& router)
{
    // On a client, the host relays every player's pose and names the player in it.
    router.on<core::NozzlePoseMsg>([this](SyncContext& ctx, core::PlayerId from, const core::NozzlePoseMsg& m) {
        on_pose(ctx, ctx.role == core::Role::Host ? from : m.sender, m);
    });
}

void NozzleShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_entities = &ctx.entities;
    m_locks = &m_lock_table;
    m_running = true;
}

void NozzleShare::stop()
{
    for (auto& [station, shown] : m_shown)
    {
        UObject* pistol = shown.pistol.Get();
        if (live_actor(pistol))
        {
            if (!user_of(pistol))
            {
                place_actor(pistol, shown.home);
            }
            set_collision(pistol, shown.collision);
        }
        // The hose is left simulating, so it doesn't freeze stretched out; the pump stops it at its next use.
    }
    m_running = false;
    m_entities = nullptr;
    m_locks = nullptr;
    m_pumps.clear();
    m_mine.clear();
    m_outgoing.clear();
    m_table.clear();
    m_shown.clear();
    m_settling.clear();
    m_hose_checked.clear();
    m_next_scan = 0.0;
    m_next_read = 0.0;
}

void NozzleShare::find_pumps(double now)
{
    if (now < m_next_scan)
    {
        return;
    }
    m_next_scan = now + k_scan_interval;
    if (!m_looked_up)
    {
        m_looked_up = true;
        m_pump_class = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, STR("/Script/GSS2.FuelStation"));
        if (!m_pump_class)
        {
            log_error(k_system, "can't find /Script/GSS2.FuelStation; nozzles in other players' hands won't show");
        }
    }
    m_pumps.clear();
    for (const core::NetId id : m_entities->ids())
    {
        UObject* obj = m_entities->actor(id);
        if (m_pump_class && obj && obj->IsA(m_pump_class))
        {
            m_pumps.push_back(id);
        }
    }
}

void NozzleShare::update(UWorld*, UObject* pawn, double now)
{
    if (!m_running || !m_entities)
    {
        return;
    }
    find_pumps(now);
    if (now >= m_next_read)
    {
        m_next_read = now + core::k_send_interval;
        read_mine(pawn, now);
    }
    for (const core::NetId station : m_table.expire(now))
    {
        log_info(k_system, std::format("nothing heard about the nozzle of pump {} for a while", station));
        put_back(station, now);
    }
    place_shown(now);
    settle(now);
}

void NozzleShare::read_mine(UObject* pawn, double now)
{
    for (const core::NetId id : m_pumps)
    {
        UObject* pistol = pistol_of(m_entities->actor(id));
        const bool holding = pawn && pistol && user_of(pistol) == pawn;
        auto it = m_mine.find(id);
        if (!holding)
        {
            if (it != m_mine.end())
            {
                m_mine.erase(it);
                m_outgoing.push_back(core::NozzlePoseMsg{core::k_no_player, id, ++m_seq, now, false, {}, {}});
            }
            continue;
        }
        if (it == m_mine.end())
        {
            it = m_mine.try_emplace(id).first;
        }
        core::Pose pose;
        read_pose(pistol, pose.pos, pose.rot);
        if (it->second.due(now, 0.0, pose.pos, pose.rot))
        {
            m_outgoing.push_back(core::NozzlePoseMsg{core::k_no_player, id, ++m_seq, now, true, pose.pos, pose.rot});
        }
    }
}

void NozzleShare::tick(SyncContext& ctx)
{
    const core::PlayerId local = ctx.session.local_id();
    const bool host = ctx.role == core::Role::Host;
    for (auto& msg : m_outgoing)
    {
        if (!m_running || local == core::k_no_player)
        {
            break;
        }
        msg.sender = local;
        if (host)
        {
            ctx.out.broadcast(msg, msg.held ? core::Channel::Unreliable : core::Channel::Reliable);
        }
        else
        {
            ctx.out.to_host(msg, msg.held ? core::Channel::Unreliable : core::Channel::Reliable);
        }
    }
    m_outgoing.clear();
}

void NozzleShare::on_pose(SyncContext& ctx, core::PlayerId from, const core::NozzlePoseMsg& msg)
{
    const double now = ctx.now;
    if (!m_running || !m_entities || from == ctx.session.local_id())
    {
        return;
    }
    // A late pose from a player who lost the pump to someone else.
    const core::PlayerId locked_by = m_locks ? m_locks->holder(msg.station) : core::k_no_player;
    if (msg.held && locked_by != core::k_no_player && locked_by != from)
    {
        return;
    }
    switch (m_table.receive(msg.station, from, msg.seq, msg.held, now))
    {
    case core::NozzleVerdict::Ignored:
        return;
    case core::NozzleVerdict::Moved:
        show(msg.station, from, msg, now);
        break;
    case core::NozzleVerdict::Released:
        put_back(msg.station, now);
        break;
    }
    if (ctx.role == core::Role::Host)
    {
        core::NozzlePoseMsg relay = msg;
        relay.sender = from;
        ctx.out.broadcast_except(from, relay, msg.held ? core::Channel::Unreliable : core::Channel::Reliable);
    }
}

void NozzleShare::on_left(SyncContext& ctx, core::PlayerId id)
{
    for (const core::NetId station : m_table.drop_player(id))
    {
        put_back(station, ctx.now);
    }
}

void NozzleShare::show(core::NetId station, core::PlayerId from, const core::NozzlePoseMsg& msg, double now)
{
    UObject* pump = m_entities->actor(station);
    UObject* pistol = pistol_of(pump);
    if (!live_actor(pistol) || user_of(pistol))
    {
        return;  // no nozzle here, or it is in the local player's hand
    }
    auto [it, fresh] = m_shown.try_emplace(station);
    Shown& shown = it->second;
    if (fresh || shown.pistol.Get() != pistol)
    {
        set_up(shown, pump, pistol);
        log_info(k_system, std::format("player {} took the nozzle of {}", from, name_of(pump)));
    }
    if (shown.holder != from)
    {
        // A new holder has its own clock and sequence numbers.
        shown.holder = from;
        shown.motion = core::Interpolator{};
    }
    shown.motion.push(core::PlayerTransform{from, msg.seq, msg.time, core::Pose{msg.pos, msg.rot, {}}}, now);
}

// The nozzle stays attached to the pump's Pistolet component, so a world move only changes its relative
// offset and putting the old world pose back restores it exactly.
void NozzleShare::set_up(Shown& shown, UObject* pump, UObject* pistol)
{
    shown.pistol = FWeakObjectPtr(pistol);
    read_pose(pistol, shown.home.pos, shown.home.rot);
    shown.collision = ask_bool(pistol, STR("GetActorEnableCollision"), true);
    set_collision(pistol, false);  // it would block the local player wherever the holder walks
    UObject* cable = field_object(pump, STR("FuelCable"));
    shown.cable = cable ? FWeakObjectPtr(cable) : FWeakObjectPtr();
    if (!cable)
    {
        return;
    }
    std::erase_if(m_settling, [&](const Settling& s) { return s.cable.Get() == cable; });
    // The pump only lets the hose simulate while its own player holds the nozzle (PistolUserChanged).
    shown.cable_ticked = ask_bool(cable, STR("IsComponentTickEnabled"), true);
    set_component_tick(cable, true);
    if (m_hose_checked.insert(m_entities->id_of(pump)).second)
    {
        tie_hose(cable, pistol, pump);
    }
}

void NozzleShare::put_back(core::NetId station, double now)
{
    auto it = m_shown.find(station);
    if (it == m_shown.end())
    {
        return;
    }
    Shown& shown = it->second;
    UObject* pistol = shown.pistol.Get();
    if (live_actor(pistol))
    {
        if (!user_of(pistol))
        {
            place_actor(pistol, shown.home);
        }
        set_collision(pistol, shown.collision);
    }
    if (shown.cable.Get() && !shown.cable_ticked)
    {
        m_settling.push_back(Settling{shown.cable, now + k_settle_for});
    }
    log_info(k_system, std::format("the nozzle of {} is back on its pump", name_of(m_entities->actor(station))));
    m_shown.erase(it);
}

void NozzleShare::place_shown(double now)
{
    for (auto it = m_shown.begin(); it != m_shown.end();)
    {
        Shown& shown = it->second;
        UObject* pistol = shown.pistol.Get();
        if (!live_actor(pistol))
        {
            it = m_shown.erase(it);
            continue;
        }
        if (user_of(pistol))
        {
            // The local player took it within a round trip of the holder; the game moves it now.
            set_collision(pistol, shown.collision);
            it = m_shown.erase(it);
            continue;
        }
        if (const auto pose = shown.motion.sample(now))
        {
            place_actor(pistol, *pose);
        }
        ++it;
    }
}

void NozzleShare::settle(double now)
{
    std::erase_if(m_settling, [&](const Settling& s) {
        if (now < s.until)
        {
            return false;
        }
        if (UObject* cable = s.cable.Get())
        {
            set_component_tick(cable, false);
        }
        return true;
    });
}

} // namespace gsscoop::game
