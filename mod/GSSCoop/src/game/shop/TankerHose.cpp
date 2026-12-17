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
constexpr const char* k_use_pistol =
    "/Game/Blueprints/Buildings/FuelStation/FuelPistolMagazine.FuelPistolMagazine_C:UsePistol";
constexpr const char* k_spawn_sound = "/Game/Blueprints/Vehicles/OilTruck_BP.OilTruck_BP_C:SpawnPouringSound";

bool is_tanker(UObject* actor)
{
    return actor && is_a(actor, STR("OilTruck_BP_C"));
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

std::string hose_text(const core::HoseState& s)
{
    return std::format("hose {}{}", s.flags & core::k_hose_out ? "out to " + short_class_name(s.target) : "stowed",
                       s.flags & core::k_hose_pouring ? ", pouring" : "");
}

} // namespace

UObject* TankerHose::pistol_of(UObject* tanker)
{
    return field_object(field_object(tanker, STR("Pistolet")), STR("ChildActor"));
}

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

} // namespace gsscoop::game
