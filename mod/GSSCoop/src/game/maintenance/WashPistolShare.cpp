#include "WashPistolShare.h"

#include "CarWashParts.h"
#include "core/Version.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/shop/StationLocks.h"
#include "WashPistolParts.h"

#include <format>
#include <string>
#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "washpistol";
constexpr auto k_cat = core::LogCat::Maintenance;
// The hose keeps simulating this long after the pistol is back, so it can hang down again.
constexpr double k_settle_for = 2.0;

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
    return obj ? narrow(obj->GetName()) : std::string{"a car wash station"};
}

core::Channel channel(bool reliable)
{
    return reliable ? core::Channel::Reliable : core::Channel::Unreliable;
}

} // namespace

void WashPistolShare::routes(SyncRouter& router)
{
    // On a client, the host relays every player's pistol and names the player in it.
    router.on<core::WashPistolMsg>([this](SyncContext& ctx, core::PlayerId from, const core::WashPistolMsg& m) {
        on_msg(ctx, ctx.role == core::Role::Host ? from : m.sender, m);
    });
}

void WashPistolShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_entities = &ctx.entities;
    m_locks = &m_lock_table;
    m_running = check_wash_pistol_layout(k_system);
}

void WashPistolShare::stop()
{
    for (auto& [station, shown] : m_shown)
    {
        UObject* pistol = shown.pistol.Get();
        if (live_actor(pistol))
        {
            if (!pistol_holder(pistol))
            {
                if (m_looks.firing(station))
                {
                    show_spray(pistol, false);
                }
                place_actor(pistol, shown.home);
            }
            set_collision(pistol, shown.collision);
        }
    }
    m_running = false;
    m_entities = nullptr;
    m_locks = nullptr;
    m_stations.clear();
    m_pistols.clear();
    m_mine.clear();
    m_outgoing.clear();
    m_table.clear();
    m_looks.clear();
    m_shown.clear();
    m_settling.clear();
    m_hose_checked.clear();
    m_failed.clear();
    m_scan.reset();
    m_read.reset();
    m_sent = 0;
    m_shown_count = 0;
}

std::string WashPistolShare::dump() const
{
    return std::format("wash pistols: {} sent, {} other players' pickups shown", m_sent, m_shown_count);
}

void WashPistolShare::find_stations(double now)
{
    if (m_scan.waiting(now))
    {
        return;
    }
    m_scan.wait(now);
    if (!m_looked_up)
    {
        m_looked_up = true;
        m_station_class = find_object_as<UClass>(STR("/Script/GSS2.CarWashStation"));
        if (!m_station_class)
        {
            log_error(k_system, "can't find /Script/GSS2.CarWashStation; pistols in other players' hands won't show");
        }
    }
    m_stations.clear();
    for (const core::NetId id : m_entities->ids())
    {
        UObject* obj = m_entities->actor(id);
        if (m_station_class && obj && obj->IsA(m_station_class))
        {
            m_stations.push_back(id);
        }
    }
    m_pistols.assign(m_stations.size(), FWeakObjectPtr());
}

void WashPistolShare::update(UWorld*, UObject* pawn, double now)
{
    if (!m_running || !m_entities)
    {
        return;
    }
    find_stations(now);
    if (!m_read.waiting(now))
    {
        m_read.wait(now);
        read_mine(pawn, now);
    }
    for (const core::NetId station : m_table.expire(now))
    {
        log_info(k_system, std::format("nothing heard about the pistol of station {} for a while", station));
        put_back(station, now);
    }
    place_shown(now);
    settle(now);
}

void WashPistolShare::read_mine(UObject* pawn, double now)
{
    for (std::size_t i = 0; i < m_stations.size(); ++i)
    {
        const core::NetId id = m_stations[i];
        UObject* pistol = m_pistols[i].Get();
        if (!pistol)
        {
            UObject* station = m_entities->actor(id);
            pistol = station ? station_pistol(station) : nullptr;
            m_pistols[i] = FWeakObjectPtr(pistol);
        }
        if (!pawn || !pistol || pistol_holder(pistol) != pawn)
        {
            if (m_mine.drop(id))
            {
                m_outgoing.push_back(Outgoing{{core::k_no_player, id, ++m_seq, now, 0, 0, {}, {}}, true});
                log_info(k_system,
                         std::format("this player put down the pistol of {}", name_of(m_entities->actor(id))));
            }
            continue;
        }
        const bool picked_up = !m_mine.holds(id);
        const core::PistolLook look{pistol_firing(pistol).value_or(false), pistol_nozzle(pistol).value_or(0)};
        core::Pose pose;
        read_pose(pistol, pose.pos, pose.rot);
        const core::PistolSend send = m_mine.read(id, look, pose.pos, pose.rot, now, 0.0);
        if (send == core::PistolSend::None)
        {
            continue;
        }
        const auto flags = static_cast<std::uint8_t>(core::k_pistol_held | (look.firing ? core::k_pistol_firing : 0));
        m_outgoing.push_back(Outgoing{{core::k_no_player, id, ++m_seq, now, flags, look.nozzle, pose.pos, pose.rot},
                                      send == core::PistolSend::Change});
        if (picked_up)
        {
            log_info(k_system, std::format("this player took the pistol of {}; its pose and spray go to the others",
                                           name_of(m_entities->actor(id))));
        }
        else if (send == core::PistolSend::Change)
        {
            trace(k_cat, k_system, "pistol of station {}: spraying {}, nozzle {}; sent", id, look.firing, look.nozzle);
        }
    }
}

void WashPistolShare::tick(SyncContext& ctx)
{
    const core::PlayerId local = ctx.session.local_id();
    const bool host = ctx.role == core::Role::Host;
    for (auto& out : m_outgoing)
    {
        if (!m_running || local == core::k_no_player)
        {
            break;
        }
        out.msg.sender = local;
        if (host)
        {
            ctx.out.broadcast(out.msg, channel(out.reliable));
        }
        else
        {
            ctx.out.to_host(out.msg, channel(out.reliable));
        }
        ++m_sent;
    }
    m_outgoing.clear();
}

void WashPistolShare::on_msg(SyncContext& ctx, core::PlayerId from, const core::WashPistolMsg& msg)
{
    const double now = ctx.now;
    if (!m_running || !m_entities || from == ctx.session.local_id())
    {
        return;
    }
    // A late pose from a player who lost the station to someone else.
    const core::PlayerId locked_by = m_locks ? m_locks->holder(msg.station) : core::k_no_player;
    if (msg.held() && locked_by != core::k_no_player && locked_by != from)
    {
        return;
    }
    bool reliable = true;
    switch (m_table.receive(msg.station, from, msg.seq, msg.held(), now))
    {
    case core::NozzleVerdict::Ignored:
        return;
    case core::NozzleVerdict::Moved: {
        const core::PistolChange change = m_looks.apply(msg.station, core::PistolLook{msg.firing(), msg.nozzle});
        reliable = change.any();
        show(msg.station, from, msg, change, now);
        break;
    }
    case core::NozzleVerdict::Released:
        put_back(msg.station, now);
        break;
    }
    if (ctx.role == core::Role::Host)
    {
        core::WashPistolMsg relay = msg;
        relay.sender = from;
        ctx.out.broadcast_except(from, relay, channel(reliable));
    }
}

void WashPistolShare::on_left(SyncContext& ctx, core::PlayerId id)
{
    for (const core::NetId station : m_table.drop_player(id))
    {
        put_back(station, ctx.now);
    }
}

void WashPistolShare::show(core::NetId station, core::PlayerId from, const core::WashPistolMsg& msg,
                           const core::PistolChange& change, double now)
{
    UObject* actor = m_entities->actor(station);
    UObject* pistol = actor ? station_pistol(actor) : nullptr;
    if (!live_actor(pistol) || pistol_holder(pistol))
    {
        // No pistol here, or it is in the local player's hand. The next pose starts over.
        m_looks.forget(station);
        return;
    }
    auto [it, fresh] = m_shown.try_emplace(station);
    Shown& shown = it->second;
    if (fresh || shown.pistol.Get() != pistol)
    {
        set_up(shown, actor, pistol);
        ++m_shown_count;
        log_info(k_system, std::format("player {} took the pistol of {}", from, name_of(actor)));
    }
    if (shown.holder != from)
    {
        // A new holder has its own clock and sequence numbers.
        shown.holder = from;
        shown.motion = core::Interpolator{};
    }
    show_look(station, from, pistol, msg, change);
    shown.motion.push(core::PlayerTransform{from, msg.seq, msg.time, core::Pose{msg.pos, msg.rot, {}}}, now);
}

void WashPistolShare::show_look(core::NetId station, core::PlayerId from, UObject* pistol,
                                const core::WashPistolMsg& msg, const core::PistolChange& change)
{
    bool ok = true;
    if (change.nozzle)
    {
        ok = show_nozzle(pistol, msg.nozzle) && ok;
    }
    if (change.start || change.stop)
    {
        ok = show_spray(pistol, change.start) && ok;
        trace(k_cat, k_system, "player {}'s pistol at station {}: spray {}", from, station,
              change.start ? "on" : "off");
    }
    if (!ok && m_failed.insert(station).second)
    {
        log_warn(k_system, std::format("couldn't show the nozzle {} or spray of the pistol at station {} (spray {})",
                                       msg.nozzle, station, msg.firing() ? "on" : "off"));
    }
}

// The pistol stays attached to the station's Pistol component, so a world move only changes its relative
// offset and putting the old world pose back restores it exactly.
void WashPistolShare::set_up(Shown& shown, UObject* station, UObject* pistol)
{
    shown.pistol = FWeakObjectPtr(pistol);
    read_pose(pistol, shown.home.pos, shown.home.rot);
    shown.collision = ask_bool(pistol, STR("GetActorEnableCollision"), true);
    set_collision(pistol, false); // it would block the local player wherever the holder walks
    UObject* cable = field_object(station, STR("FuelCable"));
    shown.cable = cable ? FWeakObjectPtr(cable) : FWeakObjectPtr();
    if (!cable)
    {
        return;
    }
    std::erase_if(m_settling, [&](const Settling& s) { return s.cable.Get() == cable; });
    shown.cable_ticked = ask_bool(cable, STR("IsComponentTickEnabled"), true);
    set_component_tick(cable, true);
    if (m_hose_checked.insert(m_entities->id_of(station)).second)
    {
        if (const std::string tied = tie_pistol_hose(cable, pistol); !tied.empty())
        {
            log_info(k_system, std::format("the hose of {} {}", name_of(station), tied));
        }
    }
}

void WashPistolShare::put_back(core::NetId station, double now)
{
    const bool firing = m_looks.forget(station);
    auto it = m_shown.find(station);
    if (it == m_shown.end())
    {
        return;
    }
    Shown& shown = it->second;
    UObject* pistol = shown.pistol.Get();
    if (live_actor(pistol))
    {
        if (!pistol_holder(pistol))
        {
            if (firing)
            {
                show_spray(pistol, false);
            }
            place_actor(pistol, shown.home);
        }
        set_collision(pistol, shown.collision);
    }
    if (shown.cable.Get() && !shown.cable_ticked)
    {
        m_settling.push_back(Settling{shown.cable, now + k_settle_for});
    }
    log_info(k_system, std::format("the pistol of {} is back on its station", name_of(m_entities->actor(station))));
    m_shown.erase(it);
}

void WashPistolShare::place_shown(double now)
{
    for (auto it = m_shown.begin(); it != m_shown.end();)
    {
        Shown& shown = it->second;
        UObject* pistol = shown.pistol.Get();
        if (!live_actor(pistol))
        {
            m_looks.forget(it->first);
            it = m_shown.erase(it);
            continue;
        }
        if (pistol_holder(pistol))
        {
            // The local player took it within a round trip of the holder; the game runs it now.
            if (m_looks.forget(it->first) && !pistol_firing(pistol).value_or(false))
            {
                show_spray(pistol, false);
            }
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

void WashPistolShare::settle(double now)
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
