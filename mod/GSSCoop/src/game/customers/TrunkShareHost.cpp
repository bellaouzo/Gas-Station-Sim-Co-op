// TrunkShare, host side: reading the trunks that are due, and carrying out what a client's player did to one.
#include "core/protocol/TrunkMessages.h"
#include "CustomerShare.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "TrunkContents.h"
#include "TrunkShare.h"

#include <format>
#include <set>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "trunks";

} // namespace

void TrunkShare::touch(core::NetId vehicle)
{
    if (vehicle != core::k_no_entity)
    {
        m_reads[vehicle].touched = true;
        m_poll.reset();
    }
}

bool TrunkShare::read_due(core::NetId vehicle)
{
    Reads& reads = m_reads[vehicle];
    if (std::exchange(reads.touched, false))
    {
        return true;
    }
    if (reads.early == 0)
    {
        return false;
    }
    --reads.early;
    return true;
}

void TrunkShare::poll_host(SyncContext& ctx)
{
    const auto send = [&](UObject* trunk, core::NetId id) {
        const auto msg = m_host.observe(read_trunk(trunk, id));
        if (msg)
        {
            ctx.out.broadcast(*msg);
        }
        if (msg && log_on(core::LogCat::Customers))
        {
            log_verbose(k_system, std::format("trunk {}: {}", id, describe(*msg)));
        }
    };
    const bool sweep = m_sweep.due(ctx.now);
    const bool level_scan = m_levels.scan_due(ctx.now);
    std::set<core::NetId> live;
    std::set<UObject*> car_trunks;
    for (const auto& [vehicle, car] : m_customers.host_cars())
    {
        live.insert(vehicle);
        const bool read = read_due(vehicle) || sweep;
        UObject* trunk = read || level_scan ? trunk_of(car) : nullptr;
        if (trunk)
        {
            car_trunks.insert(trunk);
        }
        if (trunk && read)
        {
            send(trunk, vehicle);
        }
    }
    m_levels.scan(ctx.entities, car_trunks, ctx.now);
    for (const core::NetId id : m_levels.ids())
    {
        live.insert(id);
        UObject* trunk = read_due(id) || sweep ? LevelTrunks::trunk(ctx.entities, id) : nullptr;
        if (trunk)
        {
            send(trunk, id);
        }
    }
    m_host.keep_only(live);
    std::erase_if(m_reads, [&live](const auto& entry) { return !live.contains(entry.first); });
}

core::ActionReply TrunkShare::on_level_loot(core::PlayerId from, core::NetId id)
{
    UObject* trunk = m_entities ? LevelTrunks::trunk(*m_entities, id) : nullptr;
    if (!trunk || !m_host.grant_open(id))
    {
        log_info(k_system, std::format("player {} picked level trunk {}; {}", from, id,
                                       trunk ? "it was opened already" : "it isn't here"));
        return core::ActionReply{core::ActionStatus::Denied, {}, {}};
    }
    const auto loot = m_levels.open_for_other(trunk, m_now);
    touch(id);
    if (!loot)
    {
        return core::ActionReply{core::ActionStatus::Denied, {}, {}};
    }
    ++m_loots;
    if (!loot->cards.empty())
    {
        m_card_grants.emplace_back(from, loot->cards);
    }
    log_info(k_system, std::format("player {} picked level trunk {}; opened it here for them", from, id));
    return core::ActionReply{core::ActionStatus::Accepted, core::encode_level_loot(*loot), {}};
}

core::ActionReply TrunkShare::on_loot(core::PlayerId from, core::NetId vehicle)
{
    if (m_running && m_role == core::Role::Host && m_levels.contains(vehicle))
    {
        return on_level_loot(from, vehicle);
    }
    UObject* trunk = m_running && m_role == core::Role::Host ? host_trunk(vehicle) : nullptr;
    if (!trunk)
    {
        return core::ActionReply{core::ActionStatus::Denied, {}, {}};
    }
    const core::TrunkLootMsg current = read_trunk(trunk, vehicle);
    if (!m_host.grant(current))
    {
        log_info(k_system, std::format("player {} asked for the loot of car {}'s trunk; already taken", from, vehicle));
        return core::ActionReply{core::ActionStatus::Denied, {}, {}};
    }
    empty_trunk(trunk);
    touch(vehicle);
    ++m_loots;
    if (!current.cards.empty())
    {
        m_card_grants.emplace_back(from, current.cards);
    }
    log_info(k_system,
             std::format("player {} looted the trunk of car {} ({}); emptied here", from, vehicle, describe(current)));
    return core::ActionReply{};
}

core::ActionReply TrunkShare::on_lock(core::PlayerId from, core::NetId vehicle, std::span<const std::uint8_t> args)
{
    UObject* trunk = m_running && m_role == core::Role::Host ? host_trunk(vehicle) : nullptr;
    const auto reported = core::decode_trunk_lock(args);
    if (!trunk || !reported)
    {
        return core::ActionReply{core::ActionStatus::Denied, {}, {}};
    }
    const core::TrunkLock merged = core::merge_lock(read_lock(trunk), *reported);
    write_lock(trunk, merged);
    touch(vehicle);
    log_info(k_system, std::format("player {} picked at car {}'s trunk: {} picks left, {}", from, vehicle, merged.picks,
                                   merged.locked ? "locked" : "open"));
    return core::ActionReply{};
}

core::ActionReply TrunkShare::on_fail(core::PlayerId from, core::NetId vehicle, std::span<const std::uint8_t> args)
{
    UObject* trunk = m_running && m_role == core::Role::Host ? host_trunk(vehicle) : nullptr;
    const auto fail = core::decode_trunk_fail(args);
    if (!fail)
    {
        return core::ActionReply{core::ActionStatus::BadArgs, {}, {}};
    }
    if (!trunk)
    {
        return core::ActionReply{core::ActionStatus::Denied, {}, {}};
    }
    touch(vehicle);
    if (fail->quit)
    {
        const bool cleared = quit_pick(trunk);
        log_info(k_system, std::format("player {} left the lockpick on car {}'s trunk; items {}", from, vehicle,
                                       cleared ? "cleared" : "not cleared"));
        return core::ActionReply{};
    }
    const FailedPick done = fail_pick(trunk, fail->items_cleared);
    log_info(k_system, std::format("player {} failed to pick car {}'s trunk; alarm {}, customer {}{}", from, vehicle,
                                   done.alarm ? "on" : "not set", done.sent_home ? "sent home" : "not sent home",
                                   fail->items_cleared ? ", items cleared" : ""));
    return core::ActionReply{};
}

UObject* TrunkShare::host_trunk(core::NetId vehicle) const
{
    if (UObject* car = m_customers.host_car(vehicle))
    {
        return trunk_of(car);
    }
    return m_levels.contains(vehicle) && m_entities ? LevelTrunks::trunk(*m_entities, vehicle) : nullptr;
}

core::NetId TrunkShare::host_vehicle_of(UObject* trunk) const
{
    for (const auto& [id, car] : m_customers.host_cars())
    {
        if (trunk_of(car) == trunk)
        {
            return id;
        }
    }
    const core::NetId level = m_entities ? m_entities->id_of(trunk) : core::k_no_entity;
    return m_levels.contains(level) ? level : core::k_no_entity;
}

} // namespace gsscoop::game
