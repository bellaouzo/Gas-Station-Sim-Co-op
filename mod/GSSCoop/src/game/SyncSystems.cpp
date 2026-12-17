#include "SyncSystems.h"

#include "common/Platform.h"
#include "core/DumpText.h"
#include "core/protocol/Protocol.h"
#include "core/session/NetStats.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"

#include <exception>
#include <format>
#include <string>
#include <string_view>
#include <typeinfo>
#include <utility>
#include <variant>

namespace gsscoop::game
{
namespace
{

// station actors every later sync system refers to; native class names, subclasses included
constexpr const wchar_t* k_shared_actor_classes[] = {L"Shelf",   L"FuelStation", L"CashShop",       L"TrashBin",
                                                     L"CarLift", L"Computer",    L"CarWashStation", L"PlayerVehicle"};

// Runs one part so a throw from it ends neither the frame nor the others' turn. False when it has now
// failed too often in a row to be run again.
template <class Fn>
bool contained(core::FaultCounter& faults, std::string_view name, const char* what, double now, Fn&& fn)
{
    try
    {
        fn();
        faults.passed();
        return true;
    }
    catch (...)
    {
        const auto report = faults.failed(now);
        if (report.log)
        {
            log_error("session",
                      std::format("{} {} failed: {}", name, what, core::fault_text(core::current_error(), report)));
        }
        return !report.gave_up;
    }
}

// seconds since the last take()
class Lap
{
  public:
    double take()
    {
        const double now = platform::now_seconds();
        return now - std::exchange(m_at, now);
    }

  private:
    double m_at{platform::now_seconds()};
};

} // namespace

std::string SyncSystems::system_name(const SyncSystem& system)
{
    const std::string_view name = typeid(system).name();
    const auto colon = name.rfind(':');
    return std::string(colon == std::string_view::npos ? name : name.substr(colon + 1));
}

std::vector<NameTag> SyncSystems::name_tags() const
{
    std::vector<NameTag> tags = m_puppets.name_tags();
    for (NameTag& tag : tags)
    {
        tag.activity = m_watch.activity(tag.id);
        if (tag.activity.empty())
        {
            tag.activity = m_repair_watch.activity(tag.id);
        }
    }
    return tags;
}

void SyncSystems::install(HookRegistry& hooks, bool suppress_client_logic)
{
    m_hooks = &hooks;
    if (suppress_client_logic)
    {
        m_authority.install(hooks);
    }
    m_puppets.install(hooks);
    for (const Entry& e : m_list)
    {
        if (e.always_installed || e.on(m_config))
        {
            e.system->install(hooks);
        }
    }
}

void SyncSystems::detach()
{
    for (const Entry& e : m_list)
    {
        e.system->detach();
    }
}

SyncContext SyncSystems::context(const core::Session& session, double now)
{
    return SyncContext{session, m_entities, session.role(), now, m_out, m_suppressed};
}

void SyncSystems::start(core::Session& session, bool suppressed, double now)
{
    m_out.clear();
    m_profile.reset();
    m_window.reset();
    m_net_window.reset();
    m_last_tick = 0.0;
    if (m_hooks)
    {
        m_hooks->take_frame();
        m_hooks->take_window();
    }
    m_suppressed = suppressed;
    m_now = now;
    m_route_faults.clear();
    m_puppet_faults.reset();
    m_entity_faults.reset();
    SyncContext ctx = context(session, now);
    m_entities.start(ctx.role);
    PuppetManager::check_layout("game");
    for (Entry& e : m_list)
    {
        e.update_faults.reset();
        e.tick_faults.reset();
        e.off = false;
        if (!e.on(m_config))
        {
            continue;
        }
        try
        {
            e.system->start(ctx);
        }
        catch (...)
        {
            switch_off(e, "failed to start: " + core::current_error());
        }
    }
    if (ctx.role == core::Role::Host)
    {
        for (const auto* cls : k_shared_actor_classes)
        {
            m_entities.track_all_of(cls);
        }
        m_entities.take_outgoing(); // nobody has joined yet; joiners get the snapshot
    }
}

void SyncSystems::stop()
{
    for (const Entry& e : m_list)
    {
        if (const std::string line = e.system->dump(); !line.empty())
        {
            log_verbose("session", line);
        }
    }
    // The checkout goes before the customers: it takes the replicas out of the register queues.
    for (auto it = m_list.rbegin(); it != m_list.rend(); ++it)
    {
        // One that throws must not leave the others running, with their blocks on and no session.
        try
        {
            it->system->stop();
        }
        catch (const std::exception& e)
        {
            log_error("session", std::format("{} failed to stop: {}", system_name(*it->system), e.what()));
        }
    }
    m_puppets.clear();
    m_entities.stop();
    m_out.clear();
}

std::string SyncSystems::unsaved() const
{
    std::string out;
    for (const Entry& e : m_list)
    {
        if (std::string part = e.system->unsaved(); !part.empty())
        {
            out += (out.empty() ? "" : ", ") + part;
        }
    }
    return out;
}

void SyncSystems::update(RC::Unreal::UWorld* world, RC::Unreal::UObject* local_pawn, double now)
{
    const HookRegistry::OwnWork own;
    Lap lap;
    contained(m_puppet_faults, "PuppetManager", "update", now, [&] { m_puppets.update(world, local_pawn, now); });
    m_profile.add(m_part_puppets, lap.take());
    for (Entry& e : m_list)
    {
        if (!e.off &&
            !contained(e.update_faults, e.name, "update", now, [&] { e.system->update(world, local_pawn, now); }))
        {
            switch_off(e, std::format("its update failed {} frames in a row", Entry::k_fault_limit));
        }
        m_profile.add(e.part, lap.take());
    }
}

void SyncSystems::switch_off(Entry& e, const std::string& why)
{
    e.off = true;
    log_error("session",
              std::format("{} is switched off until this session ends ({}); the other systems carry on", e.name, why));
    m_notices.add(std::format("Part of co-op stopped working ({}). The log has the details", e.name),
                  core::ToastKind::Error);
}

void SyncSystems::route_fault(core::MsgType type, const std::string& owner)
{
    const auto report = m_route_faults[static_cast<std::uint8_t>(type)].failed(m_now);
    if (report.log)
    {
        log_error("session",
                  std::format("{} failed to handle {}: {}", owner, core::msg_type_name(static_cast<std::uint8_t>(type)),
                              core::fault_text(core::current_error(), report)));
    }
}

void SyncSystems::tick(core::Session& session, double now)
{
    SyncContext ctx = context(session, now);
    const HookRegistry::OwnWork own;
    Lap lap;
    contained(m_entity_faults, "EntityRegistry", "tick", now, [&] {
        m_entities.tick(now);
        for (const auto& msg : m_entities.take_outgoing())
        {
            m_out.broadcast(msg);
        }
    });
    m_profile.add(m_part_entities, lap.take());
    for (Entry& e : m_list)
    {
        if (!e.off && !contained(e.tick_faults, e.name, "tick", now, [&] { e.system->tick(ctx); }))
        {
            switch_off(e, std::format("its tick failed {} frames in a row", Entry::k_fault_limit));
        }
        m_profile.add(e.part, lap.take());
    }
    m_out.flush(session);
    m_profile.add(m_part_sending, lap.take());
    end_frame(now);
    if (const auto net = m_net_window.report(session.stats(), now))
    {
        log_info("perf", *net);
    }
}

// The hooks' time is the game's calls since the last frame, so it is taken here rather than lapped.
void SyncSystems::end_frame(double now)
{
    const HookRegistry::FrameTime hooks = m_hooks ? m_hooks->take_frame() : HookRegistry::FrameTime{};
    m_profile.add(m_part_hooks, hooks.seconds);
    if (!hooks.top.empty())
    {
        m_profile.note(m_part_hooks, std::format("{:.1f} ms in {}", hooks.top_seconds * 1000.0, hooks.top));
    }
    if (m_slowest_message_time >= 0.001)
    {
        m_profile.note(m_part_received, std::format("{:.1f} ms in {}", m_slowest_message_time * 1000.0,
                                                    core::msg_type_name(static_cast<std::uint8_t>(m_slowest_message))));
    }
    m_slowest_message_time = 0.0;
    if (const auto slow = m_profile.end_frame(now))
    {
        log_info("perf", *slow);
    }
    if (m_last_tick > 0.0)
    {
        m_window.frame(now, now - m_last_tick, hooks.seconds, hooks.checked, hooks.top, hooks.top_seconds);
    }
    m_last_tick = now;
    if (m_window.due(now))
    {
        log_info("perf", m_window.report(now, m_hooks ? m_hooks->take_window() : std::vector<core::HookTime>{}));
    }
}

bool SyncSystems::apply(core::Session& session, const core::SessionEvent& event, double now)
{
    SyncContext ctx = context(session, now);
    m_now = now;
    const HookRegistry::OwnWork own;
    Lap lap;
    bool taken = true;
    if (const auto* r = std::get_if<core::ev::Received>(&event))
    {
        const double before = platform::now_seconds();
        m_router.route(ctx, ctx.role, r->from, *r->msg);
        if (const double took = platform::now_seconds() - before; took > m_slowest_message_time)
        {
            m_slowest_message_time = took;
            m_slowest_message = core::type_of(*r->msg);
        }
    }
    else if (const auto* j = std::get_if<core::ev::RemoteJoined>(&event))
    {
        if (j->rejoined)
        {
            log_info("session", std::format("player {} ({}) is back", j->player.id, j->player.name));
        }
        joined(ctx, j->player);
    }
    else if (const auto* l = std::get_if<core::ev::RemoteLeft>(&event))
    {
        left(ctx, *l);
    }
    else if (const auto* released = std::get_if<core::ev::SlotReleased>(&event))
    {
        m_records.on_slot_released(*released);
    }
    else if (const auto* t = std::get_if<core::ev::RemoteTransform>(&event))
    {
        if (m_config.sync_players)
        {
            m_puppets.push(t->transform, now);
        }
    }
    else
    {
        taken = false;
    }
    // Sent before the next event, so a broadcast never reaches a player who joins after it.
    m_out.flush(session);
    m_profile.add(m_part_received, lap.take());
    return taken;
}

void SyncSystems::request_action(core::Session* session, core::ActionId action, core::NetId entity, core::Bytes args,
                                 core::ActionDone done, double now)
{
    m_actions.request(session, m_out, action, entity, std::move(args), std::move(done), now);
}

void SyncSystems::dump_state(const core::Session* session, double now) const
{
    std::vector<std::string> lines =
        core::entity_lines(m_entities.table(), [this](core::NetId id) { return m_entities.actor(id) != nullptr; });
    for (const Entry& e : m_list)
    {
        if (session)
        {
            e.system->dump_state(lines, now);
        }
        if (e.off || e.update_faults.total() + e.tick_faults.total() > 0)
        {
            lines.push_back(std::format("{}: {} failed update(s), {} failed tick(s){}", e.name, e.update_faults.total(),
                                        e.tick_faults.total(), e.off ? "; switched off" : ""));
        }
    }
    for (const auto& line : m_profile.lines())
    {
        lines.push_back(line);
    }
    for (const auto& line : lines)
    {
        log_info("dump", line);
    }
}

} // namespace gsscoop::game
