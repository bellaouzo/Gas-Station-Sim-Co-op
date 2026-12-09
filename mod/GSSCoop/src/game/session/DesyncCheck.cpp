#include "DesyncCheck.h"

#include "game/economy/ClockShare.h"
#include "game/economy/MoneyShare.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "game/shop/FuelTankShare.h"
#include "game/shop/ShelfShare.h"
#include "game/shop/WarehouseShare.h"

#include <format>
#include <string>
#include <utility>

namespace gsscoop::game
{
namespace
{

namespace part = core::digest_part;

constexpr const char* k_system = "desync";

std::string details(const core::StateDigest& host, const core::StateDigest& local, std::uint8_t parts)
{
    std::string out;
    const auto add = [&out](const std::string& text) { out += (out.empty() ? "" : "; ") + text; };
    if (parts & part::k_money)
    {
        add(std::format("money {:.2f} here, {:.2f} on the host", local.money, host.money));
    }
    if (parts & part::k_time)
    {
        add(std::format("clock {} min here, {} min on the host", local.minutes, host.minutes));
    }
    if (parts & part::k_entities)
    {
        add(std::format("{} entities here, {} on the host", local.entities, host.entities));
    }
    if (parts & part::k_shelves)
    {
        add(std::format("shelf contents {:08x} here, {:08x} on the host", local.shelf_hash, host.shelf_hash));
    }
    if (parts & part::k_warehouse)
    {
        add(std::format("warehouse {:08x} here, {:08x} on the host", local.warehouse_hash, host.warehouse_hash));
    }
    if (parts & part::k_tank)
    {
        add(std::format("fuel tank {:.1f} L here, {:.1f} L on the host", local.tank, host.tank));
    }
    return out;
}

} // namespace

DesyncCheck::DesyncCheck(const MoneyShare& money, ClockShare& clock, const ShelfShare& shelves,
                         const WarehouseShare& warehouse, const FuelTankShare& tank)
    : m_money(money), m_clock(clock), m_shelves(shelves), m_warehouse(warehouse), m_tank(tank)
{
}

void DesyncCheck::routes(SyncRouter& router)
{
    router.on<core::StateDigestMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::StateDigestMsg& m) { on_digest(ctx, m.digest); });
    router.on<core::ResyncRequestMsg>([this](SyncContext& ctx, core::PlayerId from, const core::ResyncRequestMsg& m) {
        on_request(ctx, from, m.parts);
    });
}

void DesyncCheck::start(SyncContext& ctx)
{
    SyncSystem::start(ctx);
    m_tracker.reset();
    m_limiter.reset();
    m_every.wait(ctx.now);
    m_checks = 0;
    m_requests = 0;
}

void DesyncCheck::stop()
{
    m_running = false;
}

void DesyncCheck::tick(SyncContext& ctx)
{
    if (m_running && m_role == core::Role::Host && m_every.due(ctx.now))
    {
        ctx.out.broadcast(core::StateDigestMsg{gather(ctx)});
    }
}

void DesyncCheck::on_left(SyncContext&, core::PlayerId id)
{
    m_limiter.forget(id);
}

// Both sides read their own copies the same way, so they compare like for like.
core::StateDigest DesyncCheck::gather(SyncContext& ctx)
{
    core::StateDigest d;
    if (const auto money = m_money.running() ? m_money.known_balance() : std::nullopt)
    {
        d.parts |= part::k_money;
        d.money = *money;
    }
    if (const auto minutes = m_clock.total_minutes(ctx.now); minutes && *minutes >= 0)
    {
        d.parts |= part::k_time;
        d.minutes = static_cast<std::uint32_t>(*minutes);
    }
    const auto ids = ctx.entities.ids();
    d.parts |= part::k_entities;
    d.entities = static_cast<std::uint32_t>(ids.size());
    d.entity_hash = core::digest_ids(ids);
    if (m_shelves.running())
    {
        d.parts |= part::k_shelves;
        d.shelf_hash = core::digest_stock(m_shelves.stock().known_all());
    }
    // empty until the warehouse has been found and read
    if (m_warehouse.running() && !m_warehouse.stock().known_all().empty())
    {
        d.parts |= part::k_warehouse;
        d.warehouse_hash = core::digest_stock(m_warehouse.stock().known_all());
    }
    if (const auto level = m_tank.running() ? m_tank.known_level() : std::nullopt)
    {
        d.parts |= part::k_tank;
        d.tank = *level;
    }
    return d;
}

std::uint8_t DesyncCheck::settling() const
{
    std::uint8_t out = 0;
    if (m_money.holding())
    {
        out |= part::k_money;
    }
    if (m_shelves.stock().waiting() || m_shelves.stock().has_fresh())
    {
        out |= part::k_shelves;
    }
    if (m_warehouse.stock().waiting() || m_warehouse.stock().has_fresh() || m_warehouse.expecting())
    {
        out |= part::k_warehouse;
    }
    return out;
}

void DesyncCheck::on_digest(SyncContext& ctx, const core::StateDigest& host)
{
    if (!m_running)
    {
        return;
    }
    const core::StateDigest local = gather(ctx);
    const std::uint8_t checked = host.parts & local.parts & ~settling();
    const auto result = m_tracker.observe(checked, core::compare(host, local) & checked);
    ++m_checks;
    if (!result.request)
    {
        return;
    }
    log_warn(k_system, std::format("out of sync with the host on {}: {}; asking for them again",
                                   core::part_names(result.request), details(host, local, result.request)));
    if (result.given_up)
    {
        log_warn(k_system, std::format("{} still differ after {} resyncs; not asking again until they match",
                                       core::part_names(result.given_up), core::DesyncTracker::k_max_requests));
    }
    ctx.out.to_host(core::ResyncRequestMsg{result.request});
    ++m_requests;
}

void DesyncCheck::on_request(SyncContext& ctx, core::PlayerId from, std::uint8_t parts)
{
    if (!m_running)
    {
        return;
    }
    if (!m_limiter.allow(from, ctx.now))
    {
        log_verbose(k_system, std::format("player {} asked for {} again within {:.0f} s; ignored", from,
                                          core::part_names(parts), core::ResyncLimiter::k_interval));
        return;
    }
    log_info(k_system,
             std::format("player {} is out of sync on {}; sending them again", from, core::part_names(parts)));
    ++m_requests;
    if (m_resync)
    {
        m_resync(ctx, from, parts);
    }
}

void DesyncCheck::dump_state(std::vector<std::string>& out, double) const
{
    if (m_role == core::Role::Host)
    {
        out.push_back(std::format("desync check: {} resync(s) sent", m_requests));
    }
    else
    {
        out.push_back(
            std::format("desync check: {} host digest(s) compared, {} resync(s) asked for", m_checks, m_requests));
    }
}

} // namespace gsscoop::game
