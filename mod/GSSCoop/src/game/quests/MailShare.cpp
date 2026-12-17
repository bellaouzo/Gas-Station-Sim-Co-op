#include "MailShare.h"

#include "game/engine/Log.h"
#include "Quests.h"

#include <format>
#include <utility>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_system = "mail";

std::string names(const std::vector<std::string>& mails)
{
    std::string out;
    for (const auto& m : mails)
    {
        out += (out.empty() ? "" : ", ") + short_name(m);
    }
    return out;
}

} // namespace

void MailShare::routes(SyncRouter& router)
{
    router.on<core::MailOpenedMsg>(
        [this](SyncContext&, core::PlayerId from, const core::MailOpenedMsg& m) { on_opened(from, m); });
    router.on<core::MailReadMsg>([this](SyncContext&, core::PlayerId, const core::MailReadMsg& m) { on_read(m); });
    router.on<core::MailListMsg>([this](SyncContext&, core::PlayerId, const core::MailListMsg& m) { on_list(m); });
}

void MailShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_running = m_mail.check_layout(k_system);
}

void MailShare::stop()
{
    SyncSystem::stop();
    m_sync.reset();
    m_list.reset();
    m_host_list.clear();
    m_mail.reset();
    m_poll.reset();
    m_stamp.reset();
    m_changed = true;
    m_send = false;
    m_seeded = false;
    m_have_host = false;
    m_red_dot_noted = false;
}

void MailShare::tick(SyncContext& ctx)
{
    if (!m_running || !m_poll.due(ctx.now))
    {
        return;
    }
    // The poll's answer only moves with the history or with what other machines said since.
    const auto stamp = m_mail.stamp(ctx.now);
    if (stamp && stamp == m_stamp && !m_changed && !m_send)
    {
        return;
    }
    m_stamp = stamp;
    m_changed = false;
    poll(ctx);
}

void MailShare::poll(SyncContext& ctx)
{
    const auto local = m_mail.read(ctx.now);
    if (m_role == core::Role::Host)
    {
        host_learn(local);
    }
    else
    {
        add_missing(local, ctx.now);
        // Only after the host's set, so mail read before the session isn't reported again.
        const auto opened = m_have_host ? m_sync.opened_here(local) : std::vector<std::string>{};
        if (!opened.empty())
        {
            ctx.out.to_host(core::MailOpenedMsg{opened});
            log_info(k_system, std::format("read here: {}; sent to the host", names(opened)));
        }
    }
    apply(local, ctx.now);
    if (m_role == core::Role::Host)
    {
        host_send(ctx, local);
    }
}

void MailShare::host_send(SyncContext& ctx, const std::vector<core::MailEntry>& local)
{
    if (std::exchange(m_send, false))
    {
        ctx.out.broadcast(core::MailReadMsg{m_sync.read_list()});
    }
    // An empty read is a game state not there yet, not mail gone.
    auto list = local.empty() ? std::nullopt : m_list.changed(local);
    if (list)
    {
        log_info(k_system, std::format("mail list now {} mails; sent to everyone", list->size()));
        ctx.out.broadcast(core::MailListMsg{std::move(*list)});
    }
}

void MailShare::host_learn(const std::vector<core::MailEntry>& local)
{
    const auto opened = m_sync.opened_here(local);
    if (!m_seeded)
    {
        if (local.empty())
        {
            return;
        }
        m_seeded = true;
        m_send = true;
        log_info(k_system, std::format("{} of {} mails were read before the session", opened.size(), local.size()));
        return;
    }
    if (!opened.empty())
    {
        m_send = true;
        log_info(k_system, std::format("read here: {}; sent to everyone", names(opened)));
    }
}

void MailShare::apply(const std::vector<core::MailEntry>& local, double now)
{
    const auto marks = m_sync.to_mark(local);
    if (marks.empty())
    {
        return;
    }
    const int changed = m_mail.mark_read(marks, now);
    auto after = local;
    for (auto& e : after)
    {
        e.opened = e.opened || m_sync.knows(e.mail);
    }
    const bool cleared = !core::any_unread(after) && m_mail.clear_notification(now);
    log_info(k_system, std::format("marked {} read here ({} entries){}", names(marks), changed,
                                   cleared ? ", new mail notification removed" : ""));
    if (const std::string tag = m_mail.red_dot_left(marks, now); !tag.empty() && !std::exchange(m_red_dot_noted, true))
    {
        log_info(k_system, std::format("the HUD still has red dot {} for mail read elsewhere", tag));
    }
}

void MailShare::add_missing(const std::vector<core::MailEntry>& local, double now)
{
    const auto missing = core::missing_mail(local, m_host_list, m_sync);
    if (missing.empty())
    {
        return;
    }
    const auto added = m_mail.add(missing, now);
    // A mail whose class isn't loaded yet is tried again at the next poll.
    m_changed = !added || added->size() < missing.size();
    if (!added || added->empty())
    {
        return;
    }
    std::vector<std::string> paths;
    int unread = 0;
    for (const auto& m : *added)
    {
        paths.push_back(m.mail);
        unread += m.opened ? 0 : 1;
    }
    if (unread > 0)
    {
        m_mail.notify(unread, now);
    }
    log_info(k_system, std::format("added {} mails the host has: {} ({} unread)", added->size(), names(paths), unread));
}

void MailShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    host_learn(m_mail.read(ctx.now));
    const auto list = m_sync.read_list();
    ctx.out.to_player(id, core::MailReadMsg{list});
    auto mails = core::mail_list(m_mail.read(ctx.now));
    log_info(k_system,
             std::format("sent player {} the {} read mails and the {} in the list", id, list.size(), mails.size()));
    ctx.out.to_player(id, core::MailListMsg{std::move(mails)});
}

void MailShare::on_opened(core::PlayerId from, const core::MailOpenedMsg& m)
{
    if (!m_running)
    {
        return;
    }
    if (const auto added = m_sync.learn(m.mails); !added.empty())
    {
        m_send = true;
        m_changed = true;
        m_poll.reset();
        log_info(k_system, std::format("player {} read {}", from, names(added)));
    }
}

void MailShare::on_read(const core::MailReadMsg& m)
{
    if (!m_running)
    {
        return;
    }
    const auto added = m_sync.learn(m.mails);
    if (!std::exchange(m_have_host, true))
    {
        log_info(k_system, std::format("following the host's {} read mails", m.mails.size()));
    }
    else if (!added.empty())
    {
        log_info(k_system, std::format("read elsewhere: {}", names(added)));
    }
    m_changed = true;
    m_poll.reset();
}

void MailShare::on_list(const core::MailListMsg& m)
{
    if (!m_running)
    {
        return;
    }
    m_host_list = m.mails;
    m_changed = true;
    m_poll.reset();
}

} // namespace gsscoop::game
