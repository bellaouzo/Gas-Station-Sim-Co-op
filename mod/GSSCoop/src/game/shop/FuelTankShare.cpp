#include "FuelTankShare.h"

#include "game/engine/Log.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_system = "fuel";
constexpr double k_poll_interval = 0.5;
constexpr std::uint8_t k_gas_station = 0; // EFuelMagazine::GAS_STATION
constexpr float k_epsilon = core::FuelTankSync::k_epsilon;

} // namespace

void FuelTankShare::routes(SyncRouter& router)
{
    router.on<core::TankDeltaMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::TankDeltaMsg& m) { on_delta(ctx, from, m); });
    router.on<core::TankLevelMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::TankLevelMsg& m) { on_level(ctx, m); });
}

void FuelTankShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = true;
}

void FuelTankShare::stop()
{
    m_running = false;
    m_sync.reset();
    m_tank.forget();
    m_sent_capacity.reset();
    m_last_host.reset();
    m_next_poll = 0.0;
    m_watching = false;
    m_resend = false;
    m_first_level = true;
    m_mismatch_warned = false;
}

void FuelTankShare::tick(SyncContext& ctx)
{
    // Nothing a client sends reaches the host before Welcome, and the host's level sets the tank anyway.
    if (!m_running || (m_role == core::Role::Client && !ctx.session.active()) || ctx.now < m_next_poll)
    {
        return;
    }
    m_next_poll = ctx.now + k_poll_interval;
    const auto local = m_tank.read(ctx.now);
    if (!local)
    {
        return;
    }
    if (m_tank.take_changed())
    {
        m_sync.rebase();
        if (m_role == core::Role::Client && m_last_host)
        {
            m_sync.hold(*m_last_host);
        }
    }
    if (!std::exchange(m_watching, true))
    {
        log_info(k_system, std::format("watching the fuel tank: {:.1f} of {:.0f} L", local->level, local->capacity));
    }
    if (m_role == core::Role::Client)
    {
        if (const auto held = m_sync.take_held())
        {
            apply_level(ctx, *held, *local);
        }
        else if (const auto delta = m_sync.observe(local->level))
        {
            ctx.out.to_host(core::TankDeltaMsg{k_gas_station, *delta});
            log_verbose(k_system, std::format("sent tank change {:+.2f} L", *delta));
        }
        return;
    }
    const bool changed = m_sync.observe(local->level).has_value();
    if (changed || std::exchange(m_resend, false) || m_sent_capacity != local->capacity)
    {
        broadcast(ctx, *local);
    }
}

void FuelTankShare::broadcast(SyncContext& ctx, const FuelTank::Reading& now)
{
    m_sent_capacity = now.capacity;
    ctx.out.broadcast(core::TankLevelMsg{k_gas_station, std::max(now.level, 0.f), std::max(now.capacity, 0.f)});
}

void FuelTankShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (const auto local = m_running ? m_tank.read(ctx.now) : std::nullopt)
    {
        ctx.out.to_player(
            id, core::TankLevelMsg{k_gas_station, std::max(local->level, 0.f), std::max(local->capacity, 0.f)});
    }
}

// The sender has already changed its own tank. A delta the tank can't take (more than it holds) is
// answered with the real level, which puts the sender back in line.
void FuelTankShare::on_delta(SyncContext& ctx, core::PlayerId from, const core::TankDeltaMsg& d)
{
    if (!m_running || d.magazine != k_gas_station)
    {
        return;
    }
    const auto local = m_tank.read(ctx.now);
    if (!local)
    {
        m_resend = true;
        log_warn(k_system, std::format("player {} changed the fuel tank by {:+.2f} L, but it can't be read here; "
                                       "it gets this tank's level once it can",
                                       from, d.delta));
        return;
    }
    if (m_sync.known())
    {
        m_sync.observe(local->level); // a change of the host's own goes out with this broadcast
    }
    const float adjust = core::tank_target(local->level, d.delta, local->capacity) - local->level;
    if (std::fabs(adjust) >= k_epsilon)
    {
        m_tank.add(adjust, ctx.now);
    }
    const FuelTank::Reading after = m_tank.read(ctx.now).value_or(*local);
    m_sync.set_known(after.level);
    broadcast(ctx, after);
    log_verbose(k_system, std::format("player {} changed the fuel tank by {:+.2f} L; it holds {:.2f} L", from, d.delta,
                                      after.level));
}

void FuelTankShare::on_level(SyncContext& ctx, const core::TankLevelMsg& level)
{
    if (!m_running || level.magazine != k_gas_station)
    {
        return;
    }
    m_last_host = level;
    const auto local = m_tank.read(ctx.now);
    if (!local)
    {
        m_sync.hold(level);
        return;
    }
    m_sync.take_held(); // this one is newer
    apply_level(ctx, level, *local);
}

void FuelTankShare::apply_level(SyncContext& ctx, const core::TankLevelMsg& level, const FuelTank::Reading& local)
{
    // A change made here since the last poll goes to the host before it is overwritten, or it would be lost.
    if (const auto pending = m_sync.observe(local.level))
    {
        ctx.out.to_host(core::TankDeltaMsg{k_gas_station, *pending});
    }
    // AddFuel stops at the capacity, so a bigger tank on the host has to be set first.
    if (level.capacity > 0.f && std::fabs(level.capacity - local.capacity) >= k_epsilon &&
        m_tank.set_capacity(level.capacity, ctx.now))
    {
        log_info(k_system, std::format("this fuel tank held {:.0f} L, the host's {:.0f} L; using the host's",
                                       local.capacity, level.capacity));
    }
    const float adjust = level.level - local.level;
    if (std::fabs(adjust) >= k_epsilon)
    {
        m_tank.add(adjust, ctx.now);
    }
    const float actual = m_tank.read(ctx.now).value_or(local).level;
    m_sync.set_known(actual);
    if (std::exchange(m_first_level, false))
    {
        log_info(k_system,
                 std::format("sharing the host's fuel tank: {:.1f} of {:.0f} L", level.level, level.capacity));
    }
    if (std::fabs(actual - level.level) >= 0.5f && !std::exchange(m_mismatch_warned, true))
    {
        log_warn(k_system,
                 std::format("couldn't set the fuel tank to the host's {:.1f} L; it is {:.1f} L", level.level, actual));
    }
}

} // namespace gsscoop::game
