#include "RegisterWearShare.h"

#include "CashWear.h"
#include "core/ScopedSet.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/shop/checkout/CashRegister.h"

#include <algorithm>
#include <format>
#include <map>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "register";
constexpr auto k_cat = core::LogCat::Maintenance;
constexpr const char* k_durability_update = "/Game/Blueprints/Buildings/CashShop_BP.CashShop_BP_C:DurabilityUpdate";

core::RegisterWearMsg to_msg(core::NetId id, const core::RegisterWear& w, core::RegisterLook look, std::uint32_t seq)
{
    return core::RegisterWearMsg{id, std::max(w.current, 0.f), std::max(w.max, 0.f), w.critical, std::move(look), seq};
}

std::string describe(const core::MaterialLook& look)
{
    std::string out;
    for (const auto& s : look.scalars)
    {
        out += std::format("{}{}={:.3f}", out.empty() ? "" : ", ", s.name, s.value);
    }
    for (const auto& c : look.colors)
    {
        out += std::format("{}{}=({:.2f} {:.2f} {:.2f} {:.2f})", out.empty() ? "" : ", ", c.name, c.r, c.g, c.b, c.a);
    }
    return out.empty() ? "none" : out;
}

std::string name_of(UObject* obj)
{
    return obj ? narrow(obj->GetName()) : std::string("?");
}

} // namespace

void RegisterWearShare::install(HookRegistry& hooks)
{
    // Only watched, to learn what the game passes as DirtyEffect when it wears or cleans the register.
    hooks.post(k_durability_update, k_system, [this](HookCall& call) {
        if (!m_running || m_applying || m_seen_effect.size() >= 2)
        {
            return;
        }
        const auto effect = call.get<bool>("DirtyEffect");
        if (effect && m_seen_effect.insert(*effect).second)
        {
            log_info(k_system,
                     std::format("the game redrew {} with DirtyEffect={} at {:.2f} of {:.2f}", name_of(call.self()),
                                 *effect, call.get<float>("CurrentCashDurability").value_or(-1.f),
                                 call.get<float>("MaxCashDurability").value_or(-1.f)));
        }
    });
}

void RegisterWearShare::routes(SyncRouter& router)
{
    router.on<core::RegisterWornMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::RegisterWornMsg& m) { on_worn(ctx, from, m); });
    router.on<core::RegisterWearMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::RegisterWearMsg& m) { on_wear(m, ctx.now); });
}

void RegisterWearShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = check_wear_layout(k_system);
}

void RegisterWearShare::stop()
{
    m_running = false;
    m_sync.clear();
    m_streams.clear();
    m_newest.clear();
    m_poll.reset();
    m_applying = false;
    m_seen_effect.clear();
    m_announced.clear();
    m_reporters.clear();
    m_dirt_logged.clear();
    m_looks_logged.clear();
    m_host_look.clear();
    m_sent = 0;
    m_reports = 0;
    m_applied = 0;
}

std::string RegisterWearShare::dump() const
{
    return std::format("register wear: {} sent, {} reported, {} applied", m_sent, m_reports, m_applied);
}

void RegisterWearShare::tick(SyncContext& ctx)
{
    if (!m_running || (m_role == core::Role::Client && !ctx.session.active()) || !m_poll.due(ctx.now))
    {
        return;
    }
    if (m_role == core::Role::Host)
    {
        host_tick(ctx);
    }
    else
    {
        client_tick(ctx);
    }
}

void RegisterWearShare::host_tick(SyncContext& ctx)
{
    std::map<core::NetId, core::RegisterWear> now;
    std::map<core::NetId, UObject*> stations;
    for (const auto& [id, station] : cash::registers(ctx.entities))
    {
        if (const auto wear = read_wear(station))
        {
            now[id] = *wear;
            stations[id] = station;
        }
    }
    for (const auto& [id, wear] : m_sync.changed(now))
    {
        ctx.out.broadcast(to_msg(id, wear, look_of(stations[id], id), ++m_seq), m_streams.changed(id, ctx.now));
        ++m_sent;
        if (m_announced.insert(id).second)
        {
            log_info(k_system, std::format("register {} ({}) is at {:.2f} of {:.2f}{}; the players get this value", id,
                                           name_of(ctx.entities.actor(id)), wear.current, wear.max,
                                           wear.critical ? ", below the critical level" : ""));
        }
        else
        {
            trace(k_cat, k_system, "sent register {} at {:.2f} of {:.2f}{}", id, wear.current, wear.max,
                  wear.critical ? " (critical)" : "");
        }
    }
    for (const core::NetId id : m_streams.settled(ctx.now))
    {
        if (const auto it = now.find(id); it != now.end())
        {
            ctx.out.broadcast(to_msg(id, it->second, look_of(stations[id], id), ++m_seq));
            ++m_sent;
            trace(k_cat, k_system, "register {} rests at {:.2f}; sent once more", id, it->second.current);
        }
    }
}

void RegisterWearShare::client_tick(SyncContext& ctx)
{
    for (const auto& [id, station] : cash::registers(ctx.entities))
    {
        const auto local = read_wear(station);
        if (!local)
        {
            continue;
        }
        if (const auto delta = m_sync.observe(id, local->current, ctx.now))
        {
            ctx.out.to_host(core::RegisterWornMsg{id, *delta, local->critical, look_of(station, id)});
            ++m_reports;
            trace(k_cat, k_system, "register {} changed here by {:+.3f} to {:.2f}; sent to the host", id, *delta,
                  local->current);
        }
        else if (const auto host = m_sync.due(id, *local, ctx.now, k_hold))
        {
            const auto look = m_host_look.find(id);
            apply(station, id, *host, look == m_host_look.end() ? core::RegisterLook{} : look->second,
                  "the host's value");
        }
    }
}

core::RegisterLook RegisterWearShare::look_of(UObject* station, core::NetId id)
{
    core::RegisterLook look = read_look(station);
    if (!look.empty() && m_looks_logged.insert(id).second)
    {
        log_info(k_system, std::format("register {} ({}) dirt: belt {}; scanner {}", id, name_of(station),
                                       describe(look.belt), describe(look.scanner)));
    }
    return look;
}

void RegisterWearShare::apply(UObject* station, core::NetId id, const core::RegisterWear& wear,
                              const core::RegisterLook& look, const std::string& why)
{
    const auto before = read_wear(station);
    core::ScopedSet applying(m_applying, true);
    const WearApplied done = apply_wear(station, wear);
    const LookApplied drawn = look.empty() ? LookApplied{} : apply_look(station, look);
    applying.restore();
    if (!look.empty() && m_dirt_logged.insert(id).second)
    {
        log_info(k_system, std::format("register {} ({}) took {} dirt value(s) from {}{}{}", id, name_of(station),
                                       drawn.applied, why, drawn.belt ? "" : "; it has no ConveyorBeltMID",
                                       drawn.scanner ? "" : "; it has no ScannerMID"));
    }
    const auto after = read_wear(station).value_or(wear);
    if (m_role == core::Role::Client)
    {
        m_sync.applied(id, after.current);
    }
    ++m_applied;
    if (!done.written)
    {
        log_warn(k_system, std::format("couldn't set register {} ({}) to {}", id, name_of(station), why));
        return;
    }
    const bool first = m_announced.insert(id).second;
    const std::string line =
        std::format("register {} ({}) set to {}: {:.2f} of {:.2f} (was {:.2f}){}{}{}{}", id, name_of(station), why,
                    after.current, after.max, before ? before->current : -1.f, done.redrawn ? "" : ", not redrawn",
                    look.empty() ? ", no dirt values" : "", done.critical.empty() ? "" : ", called ", done.critical);
    if (first || !done.critical.empty() || !done.redrawn)
    {
        log_info(k_system, line);
    }
    else
    {
        trace(k_cat, k_system, "{}", line);
    }
}

// The sender has already changed its own register. The result goes to everyone on the next poll,
// the sender included, and the sender takes it once its own wear or sponge has stopped.
void RegisterWearShare::on_worn(SyncContext& ctx, core::PlayerId from, const core::RegisterWornMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    UObject* station = nullptr;
    for (const auto& [id, reg] : cash::registers(ctx.entities))
    {
        if (id == msg.station)
        {
            station = reg;
        }
    }
    const auto local = station ? read_wear(station) : std::nullopt;
    if (!local)
    {
        log_warn(k_system, std::format("player {} changed register {} by {:+.3f}, but it isn't a register here", from,
                                       msg.station, msg.delta));
        return;
    }
    ++m_reports;
    if (m_reporters.insert({from, msg.station}).second)
    {
        log_info(k_system,
                 std::format("player {} wore or cleaned register {} ({:+.3f}); applied here and sent to everyone", from,
                             msg.station, msg.delta));
    }
    const core::RegisterWear next{core::wear_target(local->current, msg.delta, local->max), local->max, msg.critical};
    apply(station, msg.station, next, msg.look, std::format("player {}'s change of {:+.3f}", from, msg.delta));
    m_poll.reset();
}

void RegisterWearShare::on_wear(const core::RegisterWearMsg& msg, double now)
{
    if (m_running && m_newest.newer(msg.station, msg.seq))
    {
        m_sync.on_host(msg.station, core::RegisterWear{msg.current, msg.max, msg.critical});
        if (!msg.look.empty())
        {
            m_host_look[msg.station] = msg.look;
        }
        // Taken on the next tick, unless this game is changing the register itself: an early poll then
        // would only send its own change again sooner than the rate allows.
        if (!m_sync.holding(msg.station, now, k_hold))
        {
            m_poll.reset();
        }
    }
}

void RegisterWearShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    std::size_t count = 0;
    for (const auto& [station_id, station] : cash::registers(ctx.entities))
    {
        if (const auto wear = read_wear(station))
        {
            ctx.out.to_player(id, to_msg(station_id, *wear, look_of(station, station_id), ++m_seq));
            ++count;
        }
    }
    log_info(k_system, std::format("sent player {} the wear of {} register(s)", id, count));
}

} // namespace gsscoop::game
