#include "NozzleShare.h"

#include "core/Version.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"
#include "StationLocks.h"

#include <format>
#include <string>
#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "nozzle";
// The hose keeps simulating this long after the nozzle is back, so it can hang down again.
constexpr double k_settle_for = 3.0;
// The pump's event for a nozzle taken or put back, here or by the game.
constexpr const char* k_user_changed =
    "/Game/Blueprints/Buildings/FuelStation/FuelStation_Bp.FuelStation_Bp_C:OnPistolUserchanged";

// FComponentReference, which starts with OtherActor
struct ComponentRef
{
    UObject* other_actor;
    std::uint8_t rest[0x20];
};
const Prop<ComponentRef> k_attach_end{L"AttachEndTo", {{L"OtherActor", 0x0, 0x8}}}; // UCableComponent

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

// The pump's own DisableCableTick timer, left from a local use, can stop the hose while another
// player holds the nozzle. A stopped hose stays drawn stretched out to where it was last.
void keep_ticking(UObject* cable)
{
    if (cable && !ask_bool(cable, STR("IsComponentTickEnabled"), true))
    {
        set_component_tick(cable, true);
    }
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
    const ComponentRef* end = k_attach_end.ptr(cable);
    UObject* tied_to = end ? end->other_actor : nullptr;
    if (tied_to == pistol)
    {
        return;
    }
    FunctionCall tie(cable, STR("SetAttachEndTo"));
    const bool done = tie.set<UObject*>("Actor", pistol) &&
                      tie.set<FName>("ComponentProperty", FName(STR("PistolCableLocation"), FNAME_Add)) && tie.invoke();
    log_info(k_system, std::format("the hose of {} ended at {}; {}", name_of(pump),
                                   tied_to ? narrow(tied_to->GetName()) : "its pump",
                                   done ? "tied it to the nozzle" : "could not tie it to the nozzle"));
}

} // namespace

void NozzleShare::install(HookRegistry& hooks)
{
    hooks.post(k_user_changed, k_system, [this](HookCall&) { m_look_now = true; });
}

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
    m_scan.reset();
    m_read.reset();
    m_look.reset();
    m_tick_check.reset();
    m_look_now = false;
}

void NozzleShare::find_pumps(double now)
{
    if (m_scan.waiting(now))
    {
        return;
    }
    m_scan.wait(now);
    if (!m_looked_up)
    {
        m_looked_up = true;
        m_pump_class = find_object_as<UClass>(STR("/Script/GSS2.FuelStation"));
        if (!m_pump_class)
        {
            log_error(k_system, "can't find /Script/GSS2.FuelStation; nozzles in other players' hands won't show");
        }
    }
    m_pumps = m_pump_class ? m_entities->ids_of_class(L"FuelStation") : std::vector<core::NetId>{};
}

void NozzleShare::update(UWorld*, UObject* pawn, double now)
{
    if (!m_running || !m_entities)
    {
        return;
    }
    find_pumps(now);
    if (!m_read.waiting(now))
    {
        m_read.wait(now);
        read_mine(pawn, now, std::exchange(m_look_now, false) || m_look.due(now));
    }
    for (const core::NetId station : m_table.expire(now))
    {
        log_info(k_system, std::format("nothing heard about the nozzle of pump {} for a while", station));
        put_back(station, now);
    }
    const bool check_tick = m_tick_check.due(now);
    place_shown(now, check_tick);
    settle(now, check_tick);
}

// Only a nozzle in this player's hand moves. The other pumps are looked at when the pump says its nozzle
// changed hands, and a few times a second in case that was missed.
void NozzleShare::read_mine(UObject* pawn, double now, bool all)
{
    for (const core::NetId id : m_pumps)
    {
        auto it = m_mine.find(id);
        if (!all && it == m_mine.end())
        {
            continue;
        }
        UObject* pistol = pistol_of(m_entities->actor(id));
        const bool holding = pawn && pistol && user_of(pistol) == pawn;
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
        return; // no nozzle here, or it is in the local player's hand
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
    set_collision(pistol, false); // it would block the local player wherever the holder walks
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
    if (shown.cable.Get())
    {
        m_settling.push_back(Settling{shown.cable, shown.pistol, now + k_settle_for, shown.cable_ticked});
    }
    log_info(k_system, std::format("the nozzle of {} is back on its pump", name_of(m_entities->actor(station))));
    m_shown.erase(it);
}

void NozzleShare::place_shown(double now, bool check_tick)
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
        if (check_tick)
        {
            keep_ticking(shown.cable.Get());
        }
        ++it;
    }
}

void NozzleShare::settle(double now, bool check_tick)
{
    std::erase_if(m_settling, [&](const Settling& s) {
        UObject* cable = s.cable.Get();
        if (!cable)
        {
            return true;
        }
        if (now < s.until)
        {
            if (check_tick)
            {
                keep_ticking(cable);
            }
            return false;
        }
        // A nozzle the local player took meanwhile is the pump's to handle.
        UObject* pistol = s.pistol.Get();
        if (!s.ticked && !(live_actor(pistol) && user_of(pistol)))
        {
            set_component_tick(cable, false);
        }
        return true;
    });
}

} // namespace gsscoop::game
