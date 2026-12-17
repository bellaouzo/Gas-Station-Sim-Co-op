#include "TankerHose.h"

#include "core/protocol/FuelMessages.h"
#include "game/customers/CustomerShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/ui/hud/SideNotifications.h"

#include <format>
#include <optional>
#include <set>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "fuel";
const Prop<float> k_tanker_level{L"CurrentFuelCapacity"}; // the tanker's UInventoryComponent
constexpr float k_max_distance = 1000.f;                  // cm between the client's target and the host's
constexpr const char* k_use_pistol =
    "/Game/Blueprints/Buildings/FuelStation/FuelPistolMagazine.FuelPistolMagazine_C:UsePistol";
constexpr const char* k_spawn_sound = "/Game/Blueprints/Vehicles/OilTruck_BP.OilTruck_BP_C:SpawnPouringSound";

bool is_tanker(UObject* actor)
{
    return actor && is_a(actor, STR("OilTruck_BP_C"));
}

UObject* pistol_of(UObject* tanker)
{
    return field_object(field_object(tanker, STR("Pistolet")), STR("ChildActor"));
}

std::optional<float> tanker_fuel(UObject* tanker)
{
    UObject* inv = field_object(tanker, STR("ItemInventory"));
    return k_tanker_level.get(inv);
}

UObject* attach_parent(UObject* actor)
{
    FunctionCall parent(actor, STR("GetAttachParentActor"));
    return parent.invoke() ? parent.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
}

float distance_squared(const core::Vec3& a, const core::Vec3& b)
{
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

// This world's copy of the host's target: the nearest actor of its class.
UObject* find_target(const core::HoseState& want)
{
    std::vector<UObject*> found;
    find_all_of(widen(short_class_name(want.target)), found);
    UObject* best = nullptr;
    float best_d = k_max_distance * k_max_distance;
    for (UObject* actor : found)
    {
        if (!live_actor(actor))
        {
            continue;
        }
        if (const float d = distance_squared(actor_location(actor), want.target_pos); d <= best_d)
        {
            best = actor;
            best_d = d;
        }
    }
    return best;
}

bool use_pistol(UObject* tanker, UObject* target)
{
    FunctionCall use(pistol_of(tanker), STR("UsePistol"));
    return use.set<UObject*>("UserActor", target) && use.invoke();
}

std::string hose_text(const core::HoseState& s)
{
    return std::format("hose {}{}", s.flags & core::k_hose_out ? "out to " + short_class_name(s.target) : "stowed",
                       s.flags & core::k_hose_pouring ? ", pouring" : "");
}

} // namespace

void TankerHose::install(HookRegistry& hooks)
{
    // Recorded outside sessions too, so a host that starts one with a tanker already parked knows its hose.
    hooks.post(k_use_pistol, k_system, [this](HookCall& call) {
        if (recording() && call.self())
        {
            m_uses[handle_of(call.self())] =
                Use{FWeakObjectPtr(call.self()), FWeakObjectPtr(call.get<UObject*>("UserActor").value_or(nullptr))};
            m_poll_now = m_running; // the hose moved: sent on the next tick
        }
    });
    hooks.post(k_spawn_sound, k_system, [this](HookCall& call) {
        if (!recording() || !call.self())
        {
            return;
        }
        UObject* sound = call.get<UObject*>("Sound").value_or(nullptr);
        m_sounds[handle_of(call.self())] =
            Sound{FWeakObjectPtr(call.self()), sound ? narrow(sound->GetPathName()) : std::string{},
                  call.get<core::Vec3>("Location").value_or(core::Vec3{})};
        m_poll_now = m_running;
    });
}

void TankerHose::routes(SyncRouter& router)
{
    router.on<core::TankerHoseMsg>([this](SyncContext&, core::PlayerId, const core::TankerHoseMsg& m) {
        if (!m_running)
        {
            return;
        }
        const core::HoseState* before = m_client.find(m.tanker);
        if (!before || !core::same_hose(*before, core::hose_state(m)))
        {
            log_info(k_system, m.flags & core::k_hose_gone
                                   ? std::format("host tanker {} is gone", m.tanker)
                                   : std::format("host tanker {}: {}", m.tanker, hose_text(core::hose_state(m))));
        }
        m_client.on_msg(m);
        m_poll_now = true; // shown on the next tick
    });
}

bool TankerHose::recording() const
{
    return !m_running || m_role == core::Role::Host;
}

void TankerHose::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = true;
    m_show = ctx.role == core::Role::Client && ctx.suppressed;
    m_poll.reset();
    m_scan.reset();
}

void TankerHose::stop()
{
    if (m_running && m_role == core::Role::Client)
    {
        for (auto& [id, a] : m_applied)
        {
            stow(a);
        }
        show_notice(false);
        m_markers.clear();
    }
    m_running = false;
    m_show = false;
    m_notice = false;
    m_poll_now = false;
    m_tankers.clear();
    m_pours.clear();
    m_host.clear();
    m_client.clear();
    m_applied.clear();
}

std::string TankerHose::dump() const
{
    if (m_host.size() == 0 && m_client.tankers().empty())
    {
        return {};
    }
    return std::format("tanker hoses: {} sent, {} from the host", m_host.size(), m_client.tankers().size());
}

void TankerHose::tick(SyncContext& ctx)
{
    m_show = ctx.role == core::Role::Client && ctx.suppressed;
    if (!m_running)
    {
        return;
    }
    // A hose the hook or the host just reported is handled now, without moving the regular poll.
    const bool at_once = std::exchange(m_poll_now, false);
    if (!at_once)
    {
        if (m_poll.waiting(ctx.now))
        {
            return;
        }
        m_poll.wait(ctx.now);
    }
    if (at_once || m_scan.due(ctx.now))
    {
        find_tankers();
    }
    if (m_role == core::Role::Host)
    {
        poll(ctx);
    }
    else if (m_show && m_customers.showing_replicas())
    {
        apply(ctx.now);
    }
    else
    {
        m_markers.clear(); // the host's tankers aren't shown here
    }
}

void TankerHose::on_join(SyncContext& ctx, core::PlayerId id)
{
    for (const auto& msg : m_host.snapshot())
    {
        ctx.out.to_player(id, msg);
    }
}

// Which of the host's cars are tankers changes rarely, so the cars are only gone through every few
// seconds and when a hose moves; a new tanker's hose stays stowed until its UsePistol.
void TankerHose::find_tankers()
{
    if (m_role != core::Role::Host)
    {
        return;
    }
    m_tankers.clear();
    for (const auto& [id, car] : m_customers.host_cars())
    {
        if (is_tanker(car))
        {
            m_tankers[id] = FWeakObjectPtr(car);
        }
    }
}

void TankerHose::poll(SyncContext& ctx)
{
    std::erase_if(m_uses, [](const auto& e) { return !e.second.pistol.Get(); });
    std::erase_if(m_sounds, [](const auto& e) { return !e.second.tanker.Get(); });
    std::set<core::NetId> live;
    for (const auto& [id, weak] : m_tankers)
    {
        UObject* car = weak.Get();
        if (!live_actor(car))
        {
            continue;
        }
        live.insert(id);
        const core::HoseState state = read(car, id, ctx.now);
        if (auto msg = m_host.observe(id, state))
        {
            log_info(k_system, std::format("tanker {}: {}", id, hose_text(state)));
            ctx.out.broadcast(std::move(*msg));
        }
    }
    for (auto& msg : m_host.drop_missing(live))
    {
        m_pours.erase(msg.tanker);
        ctx.out.broadcast(std::move(msg));
    }
    std::erase_if(m_pours, [&live](const auto& e) { return !live.contains(e.first); });
}

core::HoseState TankerHose::read(UObject* tanker, core::NetId id, double now)
{
    core::HoseState s;
    UObject* pistol = pistol_of(tanker);
    UObject* target = nullptr;
    const auto use = pistol ? m_uses.find(handle_of(pistol)) : m_uses.end();
    if (use != m_uses.end() && use->second.pistol.Get() == pistol)
    {
        target = use->second.target.Get();
    }
    else if (pistol)
    {
        target = attach_parent(pistol); // put out before the mod loaded
    }
    if (live_actor(target) && target != tanker && !is_a(target, STR("GSSWheeledVehicle")))
    {
        s.flags |= core::k_hose_out;
        s.target = class_path(target);
        s.target_pos = actor_location(target);
    }
    const auto fuel = tanker_fuel(tanker);
    if (fuel && m_pours[id].feed(*fuel, now))
    {
        s.flags |= core::k_hose_pouring;
        if (const auto it = m_sounds.find(handle_of(tanker)); it != m_sounds.end() && it->second.tanker.Get() == tanker)
        {
            s.sound = it->second.path;
            s.sound_pos = it->second.pos;
        }
    }
    return s;
}

void TankerHose::apply(double now)
{
    for (const auto& [id, want] : m_client.tankers())
    {
        UObject* actor = m_customers.replica_vehicle(id);
        if (!actor)
        {
            continue; // applied once the replica spawns
        }
        Applied& a = m_applied[id];
        if (a.actor.Get() != actor)
        {
            a = Applied{FWeakObjectPtr(actor)}; // a new replica starts with its hose stowed (its BeginPlay)
        }
        apply_one(id, want, a);
    }
    std::erase_if(m_applied, [this](const auto& e) { return !m_client.find(e.first); });
    // The driver's task shows "Fuel delivery next to [STATION]" and marks the valve wheel while it waits at
    // the station tank for the valve, on the host only.
    bool out = false;
    for (const auto& [id, want] : m_client.tankers())
    {
        out = out || (want.flags & core::k_hose_out);
    }
    const bool automatic = out && m_markers.automatic_valve(now);
    std::set<core::NetId> waiting;
    for (const auto& [id, want] : m_client.tankers())
    {
        if (!core::waits_for_valve(want, automatic))
        {
            continue;
        }
        waiting.insert(id);
        if (!m_markers.shown(id))
        {
            m_markers.show(id, find_target(want), now);
        }
    }
    m_markers.keep(waiting);
    show_notice(!waiting.empty());
}

void TankerHose::show_notice(bool show)
{
    if (show == m_notice)
    {
        return;
    }
    UObject* manager = notice::find_manager();
    if (!manager)
    {
        return; // tried again on the next poll
    }
    UObject* line = notice::find_line(manager, notice::k_fuel_delivery);
    if (show && !line && !notice::create(manager, notice::k_fuel_delivery))
    {
        log_warn(k_system, "could not show the fuel delivery notification");
    }
    else if (!show && line)
    {
        notice::remove(manager, line);
    }
    m_notice = show;
    log_info(k_system,
             show ? "fuel delivery notification shown for the host's tanker" : "fuel delivery notification removed");
}

void TankerHose::apply_one(core::NetId id, const core::HoseState& want, Applied& a)
{
    UObject* actor = a.actor.Get();
    const bool out = want.flags & core::k_hose_out;
    if (out != a.out || (out && want.target != a.target))
    {
        UObject* target = out ? find_target(want) : actor;
        if (!target)
        {
            if (!std::exchange(a.warned, true))
            {
                log_warn(k_system, std::format("host tanker {}: no {} near the host's here; hose not shown", id,
                                               short_class_name(want.target)));
            }
        }
        else
        {
            if (!use_pistol(actor, target))
            {
                log_warn(k_system, std::format("host tanker {}: could not call UsePistol on the replica", id));
            }
            a.out = out;
            a.target = out ? want.target : std::string{};
            a.warned = false;
            log_info(k_system, std::format("host tanker {}: replica hose {}", id, out ? "out" : "stowed"));
        }
    }
    const bool pouring = want.flags & core::k_hose_pouring;
    if (pouring && !a.pouring)
    {
        UObject* sound = want.sound.empty() ? nullptr : find_or_load_object(want.sound);
        FunctionCall spawn(actor, STR("SpawnPouringSound"));
        if (sound && spawn.set<core::Vec3>("Location", want.sound_pos) && spawn.set<UObject*>("Sound", sound) &&
            spawn.invoke())
        {
            log_info(k_system, std::format("host tanker {}: pour sound on", id));
        }
        else
        {
            log_warn(k_system, std::format("host tanker {}: pour sound '{}' can't be played", id, want.sound));
        }
        a.pouring = true;
    }
    else if (!pouring && a.pouring)
    {
        FunctionCall(actor, STR("FadePouringSound")).invoke();
        a.pouring = false;
        log_info(k_system, std::format("host tanker {}: pour sound off", id));
    }
}

void TankerHose::stow(Applied& a)
{
    UObject* actor = a.actor.Get();
    if (!live_actor(actor))
    {
        return;
    }
    if (a.pouring)
    {
        FunctionCall(actor, STR("FadePouringSound")).invoke();
    }
    if (a.out)
    {
        use_pistol(actor, actor);
    }
    a = Applied{};
}

} // namespace gsscoop::game
