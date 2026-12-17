#include "UnlockShare.h"

#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "UnlockTags.h"

#include <format>
#include <utility>
#include <vector>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::UObject;

constexpr const char* k_system = "unlocks";
// Tag names written one per line; past this many only the count is logged.
constexpr std::size_t k_named = 24;

std::string state_text(bool ui, std::uint8_t state)
{
    if (ui)
    {
        return state == core::k_ui_unlocked ? "unlocked" : state == core::k_ui_locked ? "locked" : "hidden";
    }
    return state == core::k_stuff_unlocked ? "unlocked" : "locked";
}

void log_changes(const char* what, const std::vector<core::UnlockTag>& changes, bool ui)
{
    for (std::size_t i = 0; i < changes.size() && i < k_named; ++i)
    {
        log_info(k_system, std::format("{} {} is {}", what, changes[i].tag, state_text(ui, changes[i].state)));
    }
}

} // namespace

// Host: a quest step is what opens most tags, so the tags are read on the next tick after one.
void UnlockShare::install(HookRegistry& hooks)
{
    for (const char* path : {"/Script/GSS2.ObjectiveBase:FinishObjective", "/Script/GSS2.ObjectiveBase:StartObjective"})
    {
        hooks.post(path, k_system, [this](HookCall&) {
            if (m_running && m_role == core::Role::Host)
            {
                m_poll.reset();
            }
        });
    }
}

void UnlockShare::routes(SyncRouter& router)
{
    router.on<core::UnlockTagsMsg>([this](SyncContext&, core::PlayerId, const core::UnlockTagsMsg& m) {
        if (!m_running)
        {
            return;
        }
        m_host = m;
        m_pending = true;
        m_poll.reset();
    });
}

void UnlockShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_running = UnlockTags::check_layout(k_system);
}

void UnlockShare::stop()
{
    SyncSystem::stop();
    m_singletons.clear();
    m_poll.reset();
    m_broadcast.reset();
    m_stamp.reset();
    m_host.reset();
    m_pending = false;
    m_missing_logged = false;
    m_sent = 0;
    m_applied = 0;
}

UObject* UnlockShare::manager(double now)
{
    UObject* found = m_singletons.find(L"ActionManagerSubsystem", now);
    if (!found && !m_missing_logged)
    {
        m_missing_logged = true;
        log_info(k_system, "no ActionManagerSubsystem yet; unlock tags wait for it");
    }
    return found;
}

void UnlockShare::tick(SyncContext& ctx)
{
    if (!m_running || !m_poll.due(ctx.now))
    {
        return;
    }
    if (m_role == core::Role::Host)
    {
        host_poll(ctx);
    }
    else if (m_pending)
    {
        client_apply(ctx.now);
    }
}

void UnlockShare::host_poll(SyncContext& ctx)
{
    UObject* m = manager(ctx.now);
    const auto stamp = UnlockTags::stamp(m);
    if (stamp && stamp == m_stamp && m_broadcast.last())
    {
        return;
    }
    const auto now = UnlockTags::read(m);
    if (!now)
    {
        return;
    }
    m_stamp = stamp;
    if (m_broadcast.same(*now))
    {
        return;
    }
    const auto& before = m_broadcast.last();
    const auto gameplay =
        before ? core::unlock_changes(now->gameplay, before->gameplay) : std::vector<core::UnlockTag>{};
    const auto ui = before ? core::unlock_changes(now->ui, before->ui) : std::vector<core::UnlockTag>{};
    const bool first = !before;
    m_broadcast.changed(*now);
    ctx.out.broadcast(*now);
    ++m_sent;
    if (first)
    {
        log_info(k_system, std::format("sent {} gameplay and {} UI unlock tags", now->gameplay.size(), now->ui.size()));
        return;
    }
    log_info(k_system, std::format("unlock tags changed here ({} gameplay, {} UI); sent to everyone", gameplay.size(),
                                   ui.size()));
    log_changes("host:", gameplay, false);
    log_changes("host:", ui, true);
}

void UnlockShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    const auto now = UnlockTags::read(manager(ctx.now));
    if (!now)
    {
        log_info(k_system, std::format("player {} joined before the unlock tags could be read; sent later", id));
        m_broadcast.reset();
        return;
    }
    ctx.out.to_player(id, *now);
    log_info(k_system, std::format("sent player {} the {} gameplay and {} UI unlock tags", id, now->gameplay.size(),
                                   now->ui.size()));
}

void UnlockShare::client_apply(double now)
{
    UObject* m = manager(now);
    const auto local = UnlockTags::read(m);
    if (!local || !m_host)
    {
        return;
    }
    m_pending = false;
    const auto gameplay = core::unlock_changes(m_host->gameplay, local->gameplay);
    const auto ui = core::unlock_changes(m_host->ui, local->ui);
    int failed = 0;
    for (const auto& t : gameplay)
    {
        failed += UnlockTags::set_gameplay(m, t.tag, t.state) ? 0 : 1;
    }
    for (const auto& t : ui)
    {
        failed += UnlockTags::set_ui(m, t.tag, t.state) ? 0 : 1;
    }
    if (gameplay.empty() && ui.empty())
    {
        log_info(k_system, std::format("the host's {} gameplay and {} UI unlock tags match this game's",
                                       m_host->gameplay.size(), m_host->ui.size()));
        return;
    }
    m_applied += gameplay.size() + ui.size();
    log_info(k_system, std::format("set {} gameplay and {} UI unlock tags like the host's{}", gameplay.size(),
                                   ui.size(), failed ? std::format(" ({} failed)", failed) : std::string()));
    log_changes("now", gameplay, false);
    log_changes("now", ui, true);
    // Read back, so a setter that did not take shows in the log.
    if (const auto after = UnlockTags::read(m))
    {
        const auto left = core::unlock_changes(m_host->gameplay, after->gameplay).size() +
                          core::unlock_changes(m_host->ui, after->ui).size();
        if (left > 0)
        {
            log_warn(k_system, std::format("{} unlock tags still differ from the host's after setting them", left));
        }
    }
}

std::string UnlockShare::dump() const
{
    if (!m_running)
    {
        return {};
    }
    return std::format("unlocks: {} sent, {} set like the host's{}", m_sent, m_applied,
                       m_pending ? ", host tags waiting" : "");
}

} // namespace gsscoop::game
