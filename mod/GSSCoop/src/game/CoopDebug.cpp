// CoopController's debugging aids: which categories log in detail, the state dump and the network counters.
#include "CoopController.h"
#include "core/DumpText.h"
#include "core/LogCategories.h"
#include "core/session/NetStats.h"
#include "core/Version.h"
#include "game/engine/Log.h"

#include <format>
#include <string>

namespace gsscoop::game
{
namespace
{

constexpr double k_failure_warn_interval = 10.0;

const char* role_text(core::Role role)
{
    return role == core::Role::Host ? "host" : "client";
}

} // namespace

void CoopController::apply_log_setting()
{
    const core::LogSetting setting = core::parse_log_setting(m_config.extra_logging);
    set_log_mask(setting.mask);
    for (const auto& name : setting.unknown)
    {
        log_warn("config", std::format("ExtraLogging: '{}' is not one of the parts that can be logged; see the "
                                       "comment above it in GSSCoop.ini",
                                       name));
    }
    log_info("log", "extra logging: " + core::log_setting_text(setting.mask));
}

void CoopController::dump_state(double now)
{
    const auto& id = m_net.identity();
    log_info("dump", std::format("state dump: mod {}, protocol {}, game build {}, map '{}'", id.mod_version,
                                 core::k_protocol_version, id.game_build, m_local.map_name(now)));
    if (!m_session)
    {
        log_info("dump", "no session");
    }
    else
    {
        log_info("dump", std::format("session: {} as player {}, {} other player(s), {}", role_text(m_session->role()),
                                     m_session->local_id(), m_session->remote_count(),
                                     m_session->active() ? "joined" : "not joined yet"));
        for (const auto& player : m_session->players())
        {
            log_info("dump", std::format("player {} '{}'{}, ping {}", player.id, player.name,
                                         player.is_local ? " (this game)" : "",
                                         player.ping_ms ? std::format("{} ms", *player.ping_ms) : "-"));
        }
        const auto& stats = m_session->stats();
        log_info("dump", std::format("network: in {} packets, {}; out {} packets, {}; {} send(s) failed",
                                     stats.total_in().packets, core::byte_text(stats.total_in().bytes),
                                     stats.total_out().packets, core::byte_text(stats.total_out().bytes),
                                     m_session->send_failures()));
        for (const auto& row : stats.rows())
        {
            log_info("dump",
                     std::format("network {}: in {} / {}, out {} / {}", core::msg_type_name(row.type), row.in.packets,
                                 core::byte_text(row.in.bytes), row.out.packets, core::byte_text(row.out.bytes)));
        }
    }
    for (const auto& line : core::hook_lines(m_hooks.table()))
    {
        log_info("dump", line);
    }
    m_sync.dump_state(m_session.get(), now);
    log_info("dump", "end of state dump");
}

void CoopController::warn_send_failures(double now)
{
    const std::uint64_t failures = m_session ? m_session->send_failures() : 0;
    if (failures < m_failures_warned)
    {
        m_failures_warned = failures; // a new session counts from zero
    }
    if (failures == m_failures_warned || now < m_next_failure_warn)
    {
        return;
    }
    log_warn("net", std::format("{} more packet(s) could not be sent ({} this session)", failures - m_failures_warned,
                                failures));
    m_failures_warned = failures;
    m_next_failure_warn = now + k_failure_warn_interval;
}

void CoopController::fill_net_stats(UiSnapshot& snap) const
{
    snap.log_setting = core::log_setting_text(core::parse_log_setting(m_config.extra_logging).mask);
    if (!m_session)
    {
        return;
    }
    const auto& stats = m_session->stats();
    snap.net_in = stats.total_in();
    snap.net_out = stats.total_out();
    snap.net_rows = stats.rows();
    snap.send_failures = m_session->send_failures();
}

} // namespace gsscoop::game
