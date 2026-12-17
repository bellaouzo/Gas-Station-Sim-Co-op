#include "QuestShare.h"

#include "core/ScopedSet.h"
#include "game/engine/ActorRead.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"

#include <algorithm>
#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::UFunction;
using RC::Unreal::UObject;

constexpr const char* k_system = "quests";

std::vector<core::QuestLine> lines_of(const std::vector<Quests::Live>& live)
{
    std::vector<core::QuestLine> out;
    out.reserve(live.size());
    for (const auto& l : live)
    {
        out.push_back(l.line);
    }
    return out;
}

const Quests::Live* live_line(const std::vector<Quests::Live>& live, const std::string& line)
{
    const auto it = std::find_if(live.begin(), live.end(), [&](const Quests::Live& l) { return l.line.line == line; });
    return it == live.end() ? nullptr : &*it;
}

std::string describe(const core::QuestLine& l)
{
    if (l.objective.empty())
    {
        return short_name(l.line) + " (between objectives)";
    }
    std::string text = short_name(l.line) + ": " + short_name(l.objective);
    if (l.max > 0)
    {
        text += std::format(" {}/{}", l.progress, l.max);
    }
    return text;
}

} // namespace

void QuestShare::install(HookRegistry& hooks)
{
    constexpr const char* k_finish = "/Script/GSS2.ObjectiveBase:FinishObjective";
    hooks.block_overrides(k_finish, k_system, [this](HookCall& call) { return blocks_finish(call.self()); });
    hooks.on(
        k_finish, k_system, [this](HookCall& call) { on_finish(call.self(), call.caller()); },
        [this](HookCall& call) { host_stepped(call.self(), true); });
    hooks.on(
        "/Script/GSS2.ObjectiveBase:StartObjective", k_system, [this](HookCall& call) { drop_rewards(call.self()); },
        [this](HookCall& call) { host_stepped(call.self(), false); });
    m_tutorial.install(hooks, [this] { return client_session(); });
}

void QuestShare::routes(SyncRouter& router)
{
    router.on<core::QuestStateMsg>([this](SyncContext&, core::PlayerId, const core::QuestStateMsg& m) { on_state(m); });
    router.on<core::QuestReportMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::QuestReportMsg& m) { on_report(ctx, from, m); });
}

void QuestShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
}

void QuestShare::stop()
{
    SyncSystem::stop();
    m_quests.reset();
    m_poll.reset();
    m_broadcast.reset();
    m_host_lines.clear();
    m_have_host = false;
    m_watch.reset();
    m_reports.clear();
    m_noted.clear();
    m_catch_up.reset();
    m_sequence.reset();
    m_applying = nullptr;
    m_caught_up.clear();
    m_host_finished = RC::Unreal::FWeakObjectPtr();
    m_tutorial.reset();
}

bool QuestShare::blocks_finish(UObject* objective)
{
    if (!client_session() || !objective)
    {
        return false;
    }
    if (objective == m_applying)
    {
        return false;
    }
    const std::string path = class_path(objective);
    if (Quests::host_decides(objective) || Quests::counts(objective))
    {
        note_once("skip " + path, std::format("{} would finish here; the host's game decides it", short_name(path)));
        return true;
    }
    report_done(path);
    return true;
}

// The native itself runs: a catch-up, the end of an override a catch-up let through, or a Blueprint
// calling it straight from bytecode, which can't be blocked.
void QuestShare::on_finish(UObject* objective, UFunction* caller)
{
    if (!client_session() || !objective)
    {
        return;
    }
    drop_rewards(objective);
    const std::string path = class_path(objective);
    if (objective == m_applying || m_caught_up.contains(path))
    {
        return;
    }
    // Some objectives are finished again for everything their handler hears afterwards (a toilet's, for
    // each piece of dirt cleaned), so only the first one counts.
    if (!m_noted.insert("native " + path).second)
    {
        return;
    }
    const std::string by = caller ? narrow(caller->GetName()) : std::string("the game");
    if (Quests::host_decides(objective) || Quests::counts(objective))
    {
        log_info(k_system, std::format("{} finished here ahead of the host ({}); the host's game decides it",
                                       short_name(path), by));
        return;
    }
    log_info(k_system, std::format("{} finished {} here and it can't be stopped", by, short_name(path)));
    report_done(path);
}

// Host: an objective started or finished, so the lines go out on the next tick instead of the next poll.
// A finish repeated on the same objective changes nothing more.
void QuestShare::host_stepped(UObject* objective, bool finished)
{
    if (!m_running || m_role != core::Role::Host || !objective)
    {
        return;
    }
    if (finished)
    {
        if (m_host_finished.Get() == objective)
        {
            return;
        }
        m_host_finished = RC::Unreal::FWeakObjectPtr(objective);
    }
    m_poll.reset();
}

void QuestShare::report_done(const std::string& path)
{
    if (m_noted.insert("done " + path).second)
    {
        m_reports.push_back(core::QuestReportMsg{path, 0, true});
        log_info(k_system, std::format("this player finished {}; sent to the host, which finishes and pays it",
                                       short_name(path)));
    }
}

void QuestShare::drop_rewards(UObject* objective)
{
    if (!client_session() || !objective)
    {
        return;
    }
    if (const int dropped = m_quests.drop_rewards(objective, m_now); dropped > 0)
    {
        log_info(k_system, std::format("took {} paying actions out of {} here; the host pays them", dropped,
                                       short_name(class_path(objective))));
    }
}

void QuestShare::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        return;
    }
    m_now = ctx.now;
    if (m_role == core::Role::Client)
    {
        m_tutorial.tick();
    }
    for (auto& report : std::exchange(m_reports, {}))
    {
        ctx.out.to_host(std::move(report));
    }
    if (m_poll.waiting(ctx.now))
    {
        return;
    }
    m_poll.wait(ctx.now);
    if (m_role == core::Role::Host)
    {
        host_poll(ctx);
    }
    else
    {
        client_poll(ctx);
    }
}

void QuestShare::host_poll(SyncContext& ctx)
{
    const auto lines = lines_of(m_quests.read(ctx.now));
    if (!m_broadcast.changed(lines))
    {
        return;
    }
    ctx.out.broadcast(core::QuestStateMsg{lines});
    for (const auto& l : lines)
    {
        if (l.followed)
        {
            log_info(k_system, std::format("sent quest state, {} ({} lines)", describe(l), lines.size()));
        }
    }
}

void QuestShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    const auto lines = lines_of(m_quests.read(ctx.now));
    ctx.out.to_player(id, core::QuestStateMsg{lines});
    log_info(k_system, std::format("sent player {} the {} quest lines", id, lines.size()));
}

void QuestShare::on_report(SyncContext& ctx, core::PlayerId from, const core::QuestReportMsg& report)
{
    if (!m_running)
    {
        return;
    }
    const auto live = m_quests.read(ctx.now);
    const auto lines = lines_of(live);
    const core::QuestVerdict verdict = core::judge_report(report, lines);
    const auto it = std::find_if(live.begin(), live.end(),
                                 [&](const Quests::Live& l) { return l.line.objective == report.objective; });
    const std::string name = short_name(report.objective);
    if (verdict.kind == core::QuestVerdict::Kind::Ignore || it == live.end() || !it->objective)
    {
        log_info(k_system, std::format("player {} reported {} (+{}, done {}), not the current objective here; ignored",
                                       from, name, report.added, report.done));
        return;
    }
    if (verdict.kind == core::QuestVerdict::Kind::AddProgress)
    {
        const bool ok = Quests::add_progress(it->objective, verdict.added);
        log_info(k_system, std::format("player {} added {} to {}{}", from, verdict.added, name, ok ? "" : " (failed)"));
    }
    else
    {
        const bool ok = Quests::finish(it->objective);
        log_info(k_system, std::format("player {} finished {}; finished here{}", from, name, ok ? "" : " (failed)"));
    }
    m_poll.reset();
}

void QuestShare::on_state(const core::QuestStateMsg& state)
{
    if (!m_running)
    {
        return;
    }
    if (!std::exchange(m_have_host, true))
    {
        log_info(k_system, std::format("following the host's {} quest lines", state.lines.size()));
    }
    m_host_lines = state.lines;
    m_watch.host_state_arrived();
    m_poll.reset();
}

void QuestShare::client_poll(SyncContext& ctx)
{
    const auto local = m_quests.read(ctx.now);
    if (local.empty())
    {
        return;
    }
    report_progress(ctx, local);
    if (!m_have_host)
    {
        return;
    }
    for (const auto& host : m_host_lines)
    {
        follow(ctx, host, live_line(local, host.line));
    }
}

void QuestShare::report_progress(SyncContext& ctx, const std::vector<Quests::Live>& local)
{
    for (const auto& l : local)
    {
        if (l.line.max <= 0 || l.line.objective.empty() || Quests::host_decides(l.objective))
        {
            continue;
        }
        if (const auto rise = m_watch.observe(l.line.objective, l.line.progress))
        {
            ctx.out.to_host(core::QuestReportMsg{l.line.objective, std::min(*rise, core::k_max_quest_step), false});
            log_info(k_system,
                     std::format("this player added {} to {}; sent to the host", *rise, short_name(l.line.objective)));
        }
    }
}

void QuestShare::follow(SyncContext& ctx, const core::QuestLine& host, const Quests::Live* local)
{
    const core::QuestLine* mine_line = local ? &local->line : nullptr;
    core::QuestStep step = core::plan_line(host, mine_line, false);
    // Only a line that looks behind needs this game's finished objectives read.
    if (step == core::QuestStep::FinishLocal && m_quests.finished(host.objective, ctx.now))
    {
        step = core::plan_line(host, mine_line, true);
    }
    switch (step)
    {
    case core::QuestStep::SetProgress: {
        const core::QuestLine& mine = local->line;
        if (m_watch.awaiting(mine.objective) && host.progress < mine.progress)
        {
            return;
        }
        Quests::set_progress(local->objective, host.progress, host.max, host.progress > mine.progress);
        m_watch.set_known(mine.objective, host.progress);
        trace(core::LogCat::Quests, k_system, "took the host's count, {}", describe(host));
        return;
    }
    case core::QuestStep::FinishLocal:
        catch_up(ctx, host, *local);
        return;
    case core::QuestStep::Ahead:
        note_once("ahead " + local->line.objective,
                  std::format("this game is past the host's {} on {}; waiting for the host", describe(host),
                              short_name(local->line.objective)));
        return;
    case core::QuestStep::Missing:
        note_once("missing " + host.line,
                  std::format("the host runs quest line {}, this game doesn't", short_name(host.line)));
        return;
    case core::QuestStep::None:
        return;
    }
}

void QuestShare::catch_up(SyncContext& ctx, const core::QuestLine& host, const Quests::Live& local)
{
    const std::string& objective = local.line.objective;
    const std::string name = short_name(objective);
    if (const auto seq = Quests::sequence(local.objective); seq && m_sequence.hold(objective, *seq, ctx.now))
    {
        note_once("sequence " + objective, std::format("{} still plays its sequence here; finishing it after", name));
        return;
    }
    if (!m_catch_up.allow(host.line, host.objective, objective))
    {
        note_once(
            "stuck " + objective + " " + host.objective,
            std::format("finishing objectives here hasn't reached the host's {}; left on {}", describe(host), name));
        return;
    }
    for (SyncSystem* system : m_replay)
    {
        system->before_replay(ctx);
    }
    drop_rewards(local.objective);
    core::ScopedSet applying(m_applying, local.objective);
    const bool ok = Quests::finish(local.objective);
    applying.restore();
    m_caught_up.insert(objective);
    for (SyncSystem* system : m_replay)
    {
        system->after_replay(ctx);
    }
    log_info(k_system,
             std::format("finished {} to catch up with the host's {}{}", name, describe(host), ok ? "" : " (failed)"));
}

void QuestShare::note_once(const std::string& key, const std::string& message)
{
    if (m_noted.insert(key).second)
    {
        log_info(k_system, message);
    }
}

} // namespace gsscoop::game
