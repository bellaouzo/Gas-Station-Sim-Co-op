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
constexpr double k_poll_interval = 0.5;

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
}

void MailShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
}

void MailShare::stop()
{
    SyncSystem::stop();
    m_sync.reset();
    m_mail.reset();
    m_next_poll = 0.0;
    m_send = false;
    m_seeded = false;
    m_have_host = false;
    m_red_dot_noted = false;
}

void MailShare::tick(SyncContext& ctx)
{
    if (!m_running || ctx.now < m_next_poll)
    {
        return;
    }
    m_next_poll = ctx.now + k_poll_interval;
    poll(ctx);
}

void MailShare::poll(SyncContext& ctx)
{
    const auto local = m_mail.read(ctx.now);
    if (m_role == core::Role::Host)
    {
        host_learn(local);
    }
    else if (m_have_host)
    {
        // Only after the host's set, so mail read before the session isn't reported again.
        if (const auto opened = m_sync.opened_here(local); !opened.empty())
        {
            ctx.out.to_host(core::MailOpenedMsg{opened});
            log_info(k_system, std::format("read here: {}; sent to the host", names(opened)));
        }
    }
    apply(local, ctx.now);
    if (m_role == core::Role::Host && std::exchange(m_send, false))
    {
        ctx.out.broadcast(core::MailReadMsg{m_sync.read_list()});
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

void MailShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    host_learn(m_mail.read(ctx.now));
    const auto list = m_sync.read_list();
    ctx.out.to_player(id, core::MailReadMsg{list});
    log_info(k_system, std::format("sent player {} the {} read mails", id, list.size()));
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
        m_next_poll = 0.0;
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
    m_next_poll = 0.0;
}

} // namespace gsscoop::game
