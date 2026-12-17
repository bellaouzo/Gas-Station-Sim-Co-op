#include "TrunkShare.h"

#include "core/protocol/CustomerMessages.h"
#include "core/protocol/TrunkMessages.h"
#include "CustomerShare.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/Notices.h"
#include "game/PlayerActions.h"
#include "TrunkContents.h"

#include <format>
#include <set>
#include <string_view>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "trunks";
// Runs with Opened set after a successful lockpick (BP_Lockpicking_C) or a lucky pick tool (Picklock_C).
constexpr const char* k_open_mask =
    "/Game/Blueprints/Vehicles/VehicleParts/BackMask/00_MaskBAck.00_MaskBack_C:OpenMask";
// BP_Lockpicking_C runs it on its trunk's items every time the minigame is left, before a failed open.
constexpr const char* k_clean_inventory = "/Script/GSS2.InventoryComponent:CleanInventory";

bool called_by_lockpicking(UFunction* caller)
{
    UObject* owner = caller ? caller->GetOuterPrivate() : nullptr;
    return owner && owner->GetName() == std::wstring_view(STR("BP_Lockpicking_C"));
}

std::string describe(const core::TrunkLootMsg& t)
{
    return std::format("{:.2f} money, {} items, {} cards, lock {} with {} picks{}", t.money, t.items.size(),
                       t.cards.size(), t.lock_difficulty, t.lock_picks, t.looted ? ", looted" : "");
}

} // namespace

void TrunkShare::install(HookRegistry& hooks)
{
    m_actions.handle(core::k_action_trunk_loot,
                     [this](core::PlayerId from, core::NetId vehicle, auto) { return on_loot(from, vehicle); });
    m_actions.handle(core::k_action_trunk_lock, [this](core::PlayerId from, core::NetId vehicle, auto args) {
        return on_lock(from, vehicle, args);
    });
    m_actions.handle(core::k_action_trunk_fail, [this](core::PlayerId from, core::NetId vehicle, auto args) {
        return on_fail(from, vehicle, args);
    });
    hooks.block(k_open_mask, k_system, [this](HookCall& call) { return on_open(call); });
    hooks.pre(k_clean_inventory, k_system, [this](HookCall& call) { on_clean(call); });
}

void TrunkShare::routes(SyncRouter& router)
{
    router.on<core::TrunkLootMsg>([this](SyncContext&, core::PlayerId, const core::TrunkLootMsg& m) {
        if (m_show)
        {
            m_client.on_state(m);
        }
    });
    router.on<core::CustomerGoneMsg>([this](SyncContext&, core::PlayerId, const core::CustomerGoneMsg& m) {
        m_client.forget(m.id);
        m_written.erase(m.id);
    });
}

void TrunkShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_show = ctx.role == core::Role::Client && ctx.suppressed;
    m_entities = &ctx.entities;
    m_now = ctx.now;
    m_running = true;
}

void TrunkShare::stop()
{
    m_running = false;
    m_show = false;
    m_host.clear();
    m_client.clear();
    m_levels.clear();
    m_entities = nullptr;
    m_written.clear();
    m_to_ask.clear();
    m_fails.clear();
    m_reads.clear();
    m_sweep.reset();
    m_poll.reset();
    m_loots = 0;
}

void TrunkShare::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        return;
    }
    m_entities = &ctx.entities;
    m_now = ctx.now;
    for (const core::NetId vehicle : std::exchange(m_to_ask, {}))
    {
        ask(ctx, vehicle);
    }
    send_fails(ctx);
    if (m_poll.waiting(ctx.now))
    {
        return;
    }
    m_poll.wait(ctx.now);
    if (m_role == core::Role::Host)
    {
        poll_host(ctx);
    }
    else if (m_show)
    {
        write_replicas(ctx);
    }
}

void TrunkShare::send_fails(SyncContext& ctx)
{
    for (const auto& [vehicle, fail] : std::exchange(m_fails, {}))
    {
        if (!fail.quit && !show_failed_panel(m_classes))
        {
            log_warn(k_system, "could not show the failed lockpick panel here");
        }
        const char* what = fail.quit ? "the lockpick quit" : "the failed pick";
        m_actions.request(ctx, core::k_action_trunk_fail, vehicle, core::encode_trunk_fail(fail),
                          [vehicle, what](const core::ActionOutcome& outcome) {
                              if (outcome.status != core::ActionStatus::Accepted)
                              {
                                  log_warn(k_system, std::format("the host did not carry out {} on car {}'s trunk "
                                                                 "(status {})",
                                                                 what, vehicle, static_cast<int>(outcome.status)));
                              }
                          });
    }
}

void TrunkShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    for (const auto& trunk : m_host.snapshot())
    {
        ctx.out.to_player(id, trunk);
    }
}

std::string TrunkShare::dump() const
{
    if (!m_running)
    {
        return {};
    }
    return std::format("trunks: {} sent, {} known here, {} looted through the host", m_host.size(), m_client.size(),
                       m_loots);
}

bool TrunkShare::on_open(HookCall& call)
{
    UObject* trunk = call.self();
    if (!m_running || !trunk)
    {
        return false;
    }
    if (!call.get<bool>("Opened").value_or(false))
    {
        if (m_role == core::Role::Host)
        {
            touch(host_vehicle_of(trunk)); // the failed open takes its money and zeroes its lock
        }
        return on_failed_pick(trunk);
    }
    if (m_role == core::Role::Host)
    {
        if (const core::NetId vehicle = host_vehicle_of(trunk); vehicle != core::k_no_entity)
        {
            m_host.mark_looted(vehicle);
            touch(vehicle);
            log_info(k_system, std::format("trunk {} was looted here", vehicle));
        }
        return false;
    }
    const core::NetId vehicle = m_show ? replica_vehicle_of(trunk) : core::k_no_entity;
    if (vehicle == core::k_no_entity || m_client.take_open(vehicle))
    {
        return false;
    }
    if (m_client.begin_ask(vehicle))
    {
        m_to_ask.push_back(vehicle);
        log_info(k_system, std::format("trunk of car {} opened here; asking the host for its loot", vehicle));
    }
    return true;
}

// The alarm, the customer leaving and the trunk's money are the host's; only the failure panel shows here, on
// the next tick.
bool TrunkShare::on_failed_pick(UObject* trunk)
{
    const core::NetId vehicle = m_role == core::Role::Client && m_show ? replica_vehicle_of(trunk) : core::k_no_entity;
    if (vehicle == core::k_no_entity)
    {
        return false;
    }
    const core::TrunkLootMsg* host = m_client.find(vehicle);
    const core::TrunkFail fail =
        host && !m_client.dirty(vehicle) ? core::fail_of(*host, read_trunk(trunk, vehicle)) : core::TrunkFail{};
    core::queue_fail(m_fails, vehicle, fail);
    log_info(k_system, std::format("lockpick failed on car {}'s trunk here; the host sets off the alarm{}", vehicle,
                                   fail.items_cleared ? " and empties it" : ""));
    return true;
}

// Leaving the minigame empties the replica's items here; the host's trunk has to lose them too. A failed open
// right after it replaces this report.
void TrunkShare::on_clean(HookCall& call)
{
    if (!m_running || !called_by_lockpicking(call.caller()))
    {
        return;
    }
    if (m_role == core::Role::Host)
    {
        // the host's own player left the minigame: the picks it used and the emptied items go out
        touch(host_vehicle_of(field_object(call.caller_self(), STR("FocusedActor"))));
        return;
    }
    if (!m_show)
    {
        return;
    }
    const core::NetId vehicle = replica_vehicle_of(field_object(call.caller_self(), STR("FocusedActor")));
    if (vehicle == core::k_no_entity || !m_client.has_items(vehicle))
    {
        return;
    }
    core::queue_fail(m_fails, vehicle, core::TrunkFail{true, true});
    log_info(k_system, std::format("left the lockpick on car {}'s trunk here; the host empties its items", vehicle));
}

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

void TrunkShare::write_replicas(SyncContext& ctx)
{
    for (const core::NetId vehicle : m_client.ids())
    {
        UObject* trunk = replica_trunk(vehicle);
        if (!trunk)
        {
            continue;
        }
        FWeakObjectPtr& written = m_written[vehicle];
        if (written.Get() != trunk)
        {
            m_client.rewrite(vehicle); // a new replica of the car
        }
        if (m_client.dirty(vehicle))
        {
            const core::TrunkLootMsg* state = m_client.find(vehicle);
            if (state && write_trunk(trunk, *state, m_classes))
            {
                m_client.written(vehicle);
                written = FWeakObjectPtr(trunk);
                if (log_on(core::LogCat::Customers))
                {
                    log_verbose(k_system,
                                std::format("trunk of car {} set to the host's: {}", vehicle, describe(*state)));
                }
            }
            continue;
        }
        if (const auto report = m_client.lock_report(vehicle, read_lock(trunk)))
        {
            log_info(k_system, std::format("lock of car {}'s trunk changed here ({} picks, {}); telling the host",
                                           vehicle, report->picks, report->locked ? "locked" : "open"));
            m_actions.request(ctx, core::k_action_trunk_lock, vehicle, core::encode_trunk_lock(*report), {});
        }
    }
}

void TrunkShare::ask(SyncContext& ctx, core::NetId vehicle)
{
    m_actions.request(ctx, core::k_action_trunk_loot, vehicle, {},
                      [this, vehicle](const core::ActionOutcome& outcome) { on_answer(vehicle, outcome); });
}

void TrunkShare::on_answer(core::NetId vehicle, const core::ActionOutcome& outcome)
{
    m_client.end_ask(vehicle);
    if (!m_running)
    {
        return;
    }
    const core::ActionStatus status = outcome.status;
    if (status != core::ActionStatus::Accepted)
    {
        log_info(k_system, std::format("the host kept the loot of car {}'s trunk (status {})", vehicle,
                                       static_cast<int>(status)));
        m_notices.add(status == core::ActionStatus::TimedOut ? "The host did not answer; the trunk stays shut"
                                                             : "Someone already looted this trunk",
                      core::ToastKind::Warning);
        return;
    }
    if (!m_customers.replica_vehicle(vehicle) && m_entities && LevelTrunks::trunk(*m_entities, vehicle))
    {
        level_answer(vehicle, outcome);
        return;
    }
    UObject* trunk = replica_trunk(vehicle);
    m_client.allow_open(vehicle);
    const bool opened = trunk && open_trunk(trunk);
    m_client.take_open(vehicle); // in case the open never reached the hook
    if (!opened)
    {
        log_warn(k_system,
                 std::format("the host gave this player the loot of car {}, but its trunk is gone here", vehicle));
        return;
    }
    ++m_loots;
    log_info(k_system, std::format("looted the trunk of car {} with the host's leave", vehicle));
}

// The host ran the game's open on its own copy; the items and cards it took out come in the reply.
void TrunkShare::level_answer(core::NetId trunk, const core::ActionOutcome& outcome)
{
    const auto loot = core::decode_level_loot(outcome.data);
    if (!loot)
    {
        log_warn(k_system,
                 std::format("the host opened level trunk {} for this player, but its loot can't be read", trunk));
        return;
    }
    m_levels.receive(*loot, m_classes, m_now);
    if (const core::TrunkLootMsg* state = m_client.find(trunk))
    {
        m_client.on_state(core::emptied(*state)); // shut here before the host's next poll says so
    }
    ++m_loots;
    m_notices.add("Trunk opened. Its loot is yours");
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

UObject* TrunkShare::replica_trunk(core::NetId vehicle) const
{
    if (UObject* car = m_customers.replica_vehicle(vehicle))
    {
        return trunk_of(car);
    }
    return m_entities ? LevelTrunks::trunk(*m_entities, vehicle) : nullptr;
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

core::NetId TrunkShare::replica_vehicle_of(UObject* trunk) const
{
    for (const core::NetId vehicle : m_client.ids())
    {
        if (replica_trunk(vehicle) == trunk)
        {
            return vehicle;
        }
    }
    return core::k_no_entity;
}

} // namespace gsscoop::game
