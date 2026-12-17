#include "ToggleShare.h"

#include "core/protocol/ActionMessages.h"
#include "core/ScopedSet.h"
#include "game/engine/ActorRead.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/PlayerActions.h"
#include "game/players/LocalPlayer.h"
#include "ToggleTable.h"

#include <algorithm>
#include <format>
#include <set>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "doors";
constexpr float k_max_distance = 100.f; // cm between the host's actor and the client's
constexpr std::size_t k_max_per_message = 200;

enum Problem
{
    NotFound,
    NoState,
    Locked,
    ApplyFailed,
};

const ToggleEntry* entry_at(std::uint8_t row)
{
    const auto entries = toggle_entries();
    return row < entries.size() ? &entries[row] : nullptr;
}

std::string where(const core::Vec3& p)
{
    return std::format("({:.0f}, {:.0f}, {:.0f})", p.x, p.y, p.z);
}

float distance_squared(const core::Vec3& a, const core::Vec3& b)
{
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

UObject* local_pawn()
{
    return field_object(find_local_controller(), STR("Pawn"));
}

} // namespace

void ToggleShare::install(HookRegistry& hooks)
{
    std::set<std::string_view> muted;
    const auto entries = toggle_entries();
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        const auto row = static_cast<std::uint8_t>(i);
        for (const std::string_view path : entries[i].clicks)
        {
            hooks.block(path, k_system, [this, row](HookCall& call) { return blocks(row, call.self()); });
        }
        if (!entries[i].mute_while_applying.empty() && muted.insert(entries[i].mute_while_applying).second)
        {
            hooks.block(entries[i].mute_while_applying, k_system, [this](HookCall&) { return m_mute; });
        }
    }
    m_actions.handle(core::k_action_world_toggle,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_request(from, args); });
}

void ToggleShare::routes(SyncRouter& router)
{
    router.on<core::WorldTogglesMsg>([this](SyncContext&, core::PlayerId, const core::WorldTogglesMsg& m) {
        if (!m_running)
        {
            return;
        }
        for (const core::ToggleState& s : m.toggles)
        {
            m_targets.set(s);
        }
        m_read.reset();
    });
}

void ToggleShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = true;
    check_toggle_layout(k_system); // a row whose field doesn't match stays as each game has it
}

void ToggleShare::stop()
{
    m_running = false;
    m_sent.reset();
    m_targets.reset();
    m_placed.clear();
    m_clicks.clear();
    m_singletons.clear();
    m_problems.clear();
    m_scan.reset();
    m_read.reset();
    m_applying = false;
    m_mute = false;
    m_mute_customers = false;
}

void ToggleShare::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        return;
    }
    m_now = ctx.now;
    if (!m_scan.waiting(ctx.now))
    {
        rescan(ctx.now);
    }
    if (m_role == core::Role::Client)
    {
        send_clicks(ctx);
    }
    if (m_read.waiting(ctx.now))
    {
        return;
    }
    m_read.wait(ctx.now);
    if (m_role == core::Role::Host)
    {
        send_changes(ctx);
    }
    else
    {
        m_mute_customers = ctx.suppressed;
        follow_host(ctx.now);
    }
}

void ToggleShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    const std::vector<core::ToggleState> all = read_all(ctx.now);
    for (std::size_t i = 0; i < all.size(); i += k_max_per_message)
    {
        const auto end = all.begin() + static_cast<std::ptrdiff_t>(std::min(all.size(), i + k_max_per_message));
        ctx.out.to_player(id, core::WorldTogglesMsg{{all.begin() + static_cast<std::ptrdiff_t>(i), end}});
    }
}

std::string ToggleShare::dump() const
{
    if (m_role == core::Role::Client && m_targets.size() > 0)
    {
        return std::format("followed {} door, lever and switch state(s) from the host", m_targets.size());
    }
    return {};
}

void ToggleShare::rescan(double now)
{
    m_scan.wait(now);
    m_placed.clear();
    const auto entries = toggle_entries();
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        std::vector<UObject*> found;
        find_all_of(entries[i].class_name, found);
        for (UObject* obj : found)
        {
            if (live_actor(obj) && !obj->HasAnyFlags(RF_ArchetypeObject) && is_a(obj, entries[i].class_name))
            {
                m_placed.push_back({static_cast<std::uint8_t>(i), actor_location(obj), FWeakObjectPtr(obj)});
            }
        }
    }
}

UObject* ToggleShare::find(std::uint8_t row, const core::Vec3& pos) const
{
    UObject* best = nullptr;
    float best_d = k_max_distance * k_max_distance;
    for (const Placed& p : m_placed)
    {
        UObject* actor = p.row == row ? p.actor.Get() : nullptr;
        if (!live_actor(actor))
        {
            continue;
        }
        if (const float d = distance_squared(p.pos, pos); d <= best_d)
        {
            best = actor;
            best_d = d;
        }
    }
    return best;
}

std::vector<core::ToggleState> ToggleShare::read_all(double now)
{
    std::vector<core::ToggleState> out;
    UObject* gs = game_state(now);
    for (const Placed& p : m_placed)
    {
        UObject* actor = p.actor.Get();
        const ToggleEntry* entry = entry_at(p.row);
        if (!entry || !live_actor(actor))
        {
            continue;
        }
        if (const auto state = read_toggle(*entry, actor, gs))
        {
            out.push_back({p.row, p.pos, *state});
        }
        else if (first_problem(p.row, NoState))
        {
            log_warn(k_system, std::format("can't read {} on the {}", narrow(entry->state_field), entry->name));
        }
    }
    return out;
}

void ToggleShare::send_changes(SyncContext& ctx)
{
    std::vector<core::ToggleState> changed;
    for (const core::ToggleState& s : read_all(ctx.now))
    {
        if (m_sent.changed(s))
        {
            changed.push_back(s);
            log_info(k_system,
                     std::format("the {} at {} is now {}", entry_at(s.row)->name, where(s.pos), int{s.state}));
        }
    }
    for (std::size_t i = 0; i < changed.size(); i += k_max_per_message)
    {
        const auto first = changed.begin() + static_cast<std::ptrdiff_t>(i);
        const auto end = changed.begin() + static_cast<std::ptrdiff_t>(std::min(changed.size(), i + k_max_per_message));
        ctx.out.broadcast(core::WorldTogglesMsg{{first, end}});
    }
}

// Clicks are skipped while a client: the host's game makes them, and its state comes back to this one.
bool ToggleShare::blocks(std::uint8_t row, UObject* actor)
{
    const ToggleEntry* entry = entry_at(row);
    if (m_running && m_role == core::Role::Host)
    {
        m_read.reset(); // the host's own click goes out on the next tick
    }
    if (!m_running || m_role != core::Role::Client || m_applying || replaying() || !entry || !live_actor(actor))
    {
        return false;
    }
    if (!forwards_click(*entry, actor))
    {
        // The game checks the clicking player's own inventory for the key, so the check runs here.
        if (!try_unlock(*entry, actor))
        {
            if (first_problem(row, Locked))
            {
                log_info(k_system, std::format("the {} is locked here; this click stays in this game", entry->name));
            }
            return false;
        }
        log_info(k_system,
                 std::format("this player's key unlocked the {}; asking the host to unlock it too", entry->name));
    }
    // Open here, by this player's key or the host's state, so the host opens its lock if it is still shut.
    const bool unlock = entry->lock_row >= 0;
    const core::Vec3 pos = actor_location(actor);
    const auto queued = std::find_if(m_clicks.begin(), m_clicks.end(), [&](const core::ToggleClickArgs& c) {
        return c.row == row && distance_squared(c.pos, pos) < 1.f;
    });
    if (queued != m_clicks.end())
    {
        queued->unlock = queued->unlock || unlock;
        return true;
    }
    m_clicks.push_back({row, pos, unlock});
    log_info(k_system, std::format("asked the host to use the {} at {}", entry->name, where(pos)));
    return true;
}

void ToggleShare::send_clicks(SyncContext& ctx)
{
    for (const core::ToggleClickArgs& click : std::exchange(m_clicks, {}))
    {
        const std::string_view name = entry_at(click.row)->name;
        m_actions.request(ctx, core::k_action_world_toggle, core::k_no_entity, core::encode_toggle_click(click),
                          [name](const core::ActionOutcome& outcome) {
                              if (outcome.status == core::ActionStatus::Accepted)
                              {
                                  log_info(k_system, std::format("the host used the {}", name));
                              }
                              else
                              {
                                  log_info(k_system, std::format("the host did not use the {} (status {})", name,
                                                                 static_cast<int>(outcome.status)));
                              }
                          });
    }
}

void ToggleShare::follow_host(double now)
{
    for (const core::ToggleState& target : m_targets.all())
    {
        follow_one(target, now);
    }
}

void ToggleShare::follow_one(const core::ToggleState& target, double now)
{
    const ToggleEntry* entry = entry_at(target.row);
    UObject* actor = entry ? find(target.row, target.pos) : nullptr;
    if (!actor)
    {
        if (entry && first_problem(target.row, NotFound))
        {
            log_info(k_system, std::format("no {} near {} in this game yet", entry->name, where(target.pos)));
        }
        return;
    }
    UObject* gs = game_state(now);
    const auto local = read_toggle(*entry, actor, gs);
    if (!local)
    {
        return;
    }
    const core::ToggleKey key = core::toggle_key(target.row, target.pos);
    switch (m_targets.step(key, *local, entry->write_fallback, now, !entry->lock_parts.empty() || entry->latched))
    {
    case core::ToggleStep::Done:
    case core::ToggleStep::Wait:
        return;
    case core::ToggleStep::Apply: {
        ReplayScope replay;
        core::ScopedSet applying(m_applying, true);
        core::ScopedSet mute(m_mute, m_mute_customers && !entry->mute_while_applying.empty());
        const bool called = apply_toggle(*entry, actor, gs, local_pawn(), target.state);
        mute.restore();
        applying.restore();
        if (called)
        {
            log_info(k_system, std::format("set the {} to the host's state {}", entry->name, int{target.state}));
        }
        else if (first_problem(target.row, ApplyFailed))
        {
            log_warn(k_system, std::format("could not apply the host's state to the {}", entry->name));
        }
        return;
    }
    case core::ToggleStep::Write:
        if (write_toggle(*entry, actor, gs, target.state))
        {
            log_info(k_system, std::format("wrote the host's state {} into the {}", int{target.state}, entry->name));
        }
        return;
    }
}

core::ActionReply ToggleShare::on_request(core::PlayerId from, std::span<const std::uint8_t> data)
{
    const auto args = core::decode_toggle_click(data);
    const ToggleEntry* entry = args ? entry_at(args->row) : nullptr;
    if (!entry)
    {
        return {core::ActionStatus::BadArgs, {}, std::nullopt};
    }
    UObject* actor = m_running && m_role == core::Role::Host ? find(args->row, args->pos) : nullptr;
    if (!actor)
    {
        log_warn(k_system, std::format("player {} used a {} at {} that isn't in this world; ignored", from, entry->name,
                                       where(args->pos)));
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    // As if the host's own player had clicked it, so the host's AI sees the change.
    UObject* gs = game_state(m_now);
    const auto before = read_toggle(*entry, actor, gs);
    bool done = false;
    if (args->unlock && unlock_for(from, *entry, actor) && !try_unlock(*entry, actor))
    {
        // The click would check the host's own player for the key.
        done = apply_toggle(*entry, actor, gs, local_pawn(), 1);
    }
    else
    {
        done = click_toggle(actor, local_pawn());
    }
    if (!done)
    {
        log_warn(k_system, std::format("could not use the {} here", entry->name));
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    m_read.reset();
    const auto after = read_toggle(*entry, actor, gs);
    log_info(k_system, std::format("player {} used the {}; {}", from, entry->name,
                                   before != after && after ? std::format("it is now {}", int{*after})
                                                            : std::string("no change yet")));
    return {};
}

// The client's key opened its own copy; the host's opens without the host's key.
bool ToggleShare::unlock_for(core::PlayerId from, const ToggleEntry& entry, UObject* actor)
{
    const ToggleEntry* lock = entry.lock_row >= 0 ? entry_at(static_cast<std::uint8_t>(entry.lock_row)) : nullptr;
    if (!lock)
    {
        return false;
    }
    if (read_toggle(*lock, actor, nullptr).value_or(0) != 0)
    {
        return true;
    }
    if (!unlock_toggle(*lock, actor))
    {
        log_warn(k_system, std::format("could not unlock the {} for player {}", entry.name, from));
        return false;
    }
    log_info(k_system, std::format("player {} unlocked the {} with their key; unlocked here too", from, entry.name));
    return true;
}

} // namespace gsscoop::game
