#include "RoofFloorShare.h"

#include "core/protocol/ActionMessages.h"
#include "core/protocol/HammerMessages.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"

#include <array>
#include <format>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_system = "hammer";
const std::string k_roof = "roof";

const std::array<std::string, 1 + core::k_floor_kinds> k_keys{k_roof, core::floor_tag(0), core::floor_tag(1)};

std::uint8_t kind_of(const std::string& key)
{
    return key == core::floor_tag(0) ? 0 : 1;
}

std::string what(const std::string& key)
{
    return key == k_roof ? "the roof" : "floor " + key;
}

} // namespace

void RoofFloorShare::install(HookRegistry&)
{
    m_actions.handle(core::k_action_set_roof, [this](core::PlayerId from, core::NetId, auto args) {
        const auto roof = core::decode_roof_arg(args);
        const bool ok = roof && roof->valid() && core::is_roof_level(roof->level);
        return on_action(from, k_roof, ok ? std::optional<std::string>(roof->level) : std::nullopt);
    });
    m_actions.handle(core::k_action_set_floor, [this](core::PlayerId from, core::NetId, auto args) {
        const auto floor = core::decode_floor_arg(args);
        const bool ok = floor && floor->valid();
        return on_action(from, ok ? core::floor_tag(floor->kind) : "",
                         ok ? std::optional<std::string>(floor->material) : std::nullopt);
    });
}

void RoofFloorShare::routes(SyncRouter& router)
{
    router.on<core::RoofLevelMsg>([this](SyncContext&, core::PlayerId, const core::RoofLevelMsg& m) {
        if (core::is_roof_level(m.level))
        {
            on_state(k_roof, m.level);
        }
    });
    router.on<core::FloorMaterialMsg>([this](SyncContext&, core::PlayerId, const core::FloorMaterialMsg& m) {
        on_state(core::floor_tag(m.kind), m.material);
    });
}

void RoofFloorShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_running = HammerEdits::check_layout(k_system);
}

void RoofFloorShare::stop()
{
    m_running = false;
    m_edits.clear();
    m_sync.clear();
    m_busy.clear();
    m_scan.reset();
    m_incoming.clear();
    m_sent = 0;
    m_made = 0;
    m_failed = 0;
}

void RoofFloorShare::update(RC::Unreal::UWorld*, RC::Unreal::UObject* pawn, double now)
{
    if (!m_running)
    {
        return;
    }
    const HammerOpen open = m_edits.open(pawn);
    set_busy(k_keys[0], open.edit == HammerEdit::Roof, now);
    for (std::uint8_t kind = 0; kind < core::k_floor_kinds; ++kind)
    {
        set_busy(k_keys[1 + kind], open.floor == kind, now);
    }
}

void RoofFloorShare::set_busy(const std::string& key, bool busy, double now)
{
    if (busy)
    {
        m_busy.insert(key);
        m_sync.touched(key, now);
    }
    else if (m_busy.erase(key) > 0)
    {
        m_scan.reset(); // closed: what was chosen is read on the next tick
    }
}

void RoofFloorShare::tick(SyncContext& ctx)
{
    if (!m_running || ctx.session.local_id() == core::k_no_player)
    {
        return;
    }
    m_now = ctx.now;
    if (m_scan.waiting(ctx.now))
    {
        return;
    }
    m_scan.wait(ctx.now);
    for (const std::string& key : k_keys)
    {
        // A floor shows each material the player looks at before one is chosen.
        const bool busy = m_busy.contains(key);
        const auto here = busy && key != k_roof ? std::nullopt : read(key, ctx.now);
        if (!here)
        {
            continue;
        }
        if (m_sync.seen(key, *here, ctx.now))
        {
            report(ctx, key, *here);
        }
        if (busy)
        {
            continue;
        }
        if (host())
        {
            take_incoming(ctx, key, *here);
        }
        else
        {
            follow_host(key, *here);
        }
    }
}

std::optional<std::string> RoofFloorShare::read(const std::string& key, double now)
{
    return key == k_roof ? m_edits.roof(now) : m_edits.floor(kind_of(key), now);
}

bool RoofFloorShare::apply(const std::string& key, const std::string& value, double now)
{
    std::string why;
    const bool ok =
        key == k_roof ? m_edits.set_roof(value, now, why) : m_edits.set_floor(kind_of(key), value, now, why);
    if (!ok)
    {
        ++m_failed;
        log_warn(k_system, std::format("could not change {} to {}: {}", what(key), value, why));
        return false;
    }
    m_sync.applying(key, now);
    ++m_made;
    return true;
}

void RoofFloorShare::send(const std::string& key, const std::string& value,
                          const std::function<void(core::MessageRef)>& out)
{
    if (key == k_roof)
    {
        const core::RoofLevelMsg msg{value};
        if (msg.valid())
        {
            out(msg);
        }
        return;
    }
    const core::FloorMaterialMsg msg{kind_of(key), value};
    if (msg.valid())
    {
        out(msg);
    }
}

void RoofFloorShare::report(SyncContext& ctx, const std::string& key, const std::string& value)
{
    if (key != k_roof)
    {
        // The hammer repaints the one floor it has open; the save and the other machines use one material.
        std::string why;
        m_edits.set_floor(kind_of(key), value, ctx.now, why);
    }
    ++m_sent;
    if (host())
    {
        send(key, value, [&](core::MessageRef m) { ctx.out.broadcast(m); });
        log_info(k_system, std::format("this player changed {} to {}; sent to everyone", what(key), value));
        return;
    }
    m_sync.on_host(key, value); // the host takes it, so it isn't put back
    const std::string name = what(key);
    core::Bytes args = key == k_roof ? core::encode_roof_arg(core::RoofLevelMsg{value})
                                     : core::encode_floor_arg(core::FloorMaterialMsg{kind_of(key), value});
    m_actions.request(ctx, key == k_roof ? core::k_action_set_roof : core::k_action_set_floor, core::k_no_entity,
                      std::move(args), [name](const core::ActionOutcome& outcome) {
                          if (outcome.status != core::ActionStatus::Accepted)
                          {
                              log_warn(k_system, std::format("the host didn't take the change of {} (status {})", name,
                                                             static_cast<int>(outcome.status)));
                          }
                      });
    log_info(k_system, std::format("this player changed {} to {}; asking the host to make it too", name, value));
}

// Host: a client's change, once this player's hammer doesn't have the same thing open.
void RoofFloorShare::take_incoming(SyncContext& ctx, const std::string& key, const std::string& here)
{
    auto it = m_incoming.find(key);
    if (it == m_incoming.end())
    {
        return;
    }
    const Incoming in = it->second;
    m_incoming.erase(it);
    if (!core::same_value(here, in.value) && !apply(key, in.value, ctx.now))
    {
        send(key, here, [&](core::MessageRef m) { ctx.out.to_player(in.from, m); });
        return;
    }
    send(key, in.value, [&](core::MessageRef m) { ctx.out.broadcast_except(in.from, m, core::Channel::Reliable); });
    log_info(k_system,
             std::format("player {} changed {} to {}; made here and sent to the others", in.from, what(key), in.value));
}

void RoofFloorShare::follow_host(const std::string& key, const std::string& here)
{
    if (const auto value = m_sync.due(key, here); value && apply(key, *value, m_now))
    {
        m_sync.made(key);
        log_info(k_system, std::format("{} is now {}, as on the host (was {})", what(key), *value, here));
    }
}

void RoofFloorShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    std::size_t sent = 0;
    for (const std::string& key : k_keys)
    {
        if (const auto value = read(key, ctx.now))
        {
            send(key, *value, [&](core::MessageRef m) { ctx.out.to_player(id, m); });
            ++sent;
        }
    }
    log_info(k_system, std::format("sent player {} {} roof and floor looks", id, sent));
}

core::ActionReply RoofFloorShare::on_action(core::PlayerId from, const std::string& key,
                                            std::optional<std::string> value)
{
    if (!m_running || !value)
    {
        return core::ActionReply{core::ActionStatus::BadArgs, {}, {}};
    }
    m_incoming[key] = Incoming{from, std::move(*value)};
    m_scan.reset();
    return core::ActionReply{};
}

void RoofFloorShare::on_state(const std::string& key, const std::string& value)
{
    if (!m_running || host())
    {
        return;
    }
    const auto before = m_sync.host_value(key);
    m_sync.on_host(key, value);
    m_scan.reset();
    if (!before || *before != value)
    {
        log_info(k_system,
                 std::format("the host's {} is {}{}", what(key), value,
                             m_busy.contains(key) ? "; it waits while this player's hammer has it open" : ""));
    }
}

std::string RoofFloorShare::dump() const
{
    if (!m_running)
    {
        return {};
    }
    return std::format("roof and floors: {} changes sent, {} made here, {} failed, {} followed from the host", m_sent,
                       m_made, m_failed, m_sync.host_count());
}

} // namespace gsscoop::game
