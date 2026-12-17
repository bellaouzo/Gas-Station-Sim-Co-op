#include "CoopController.h"
#include "core/session/SessionPump.h"
#include "game/engine/Log.h"

#include <format>
#include <type_traits>
#include <variant>

namespace gsscoop::game
{

void CoopController::pump_network(double now)
{
    core::pump_session(*m_session, m_transport->poll(), [&](const core::SessionEvent& event) {
        // A throw here would drop every event polled after this one, reliable messages included.
        try
        {
            m_ui.on_event(event, m_session->role() == core::Role::Host, now);
            if (std::holds_alternative<core::ev::RemoteJoined>(event))
            {
                m_pose_stream.reset(); // a new player has no pose of ours yet
            }
            if (!m_sync.apply(*m_session, event, now))
            {
                apply(event, now);
            }
        }
        catch (...)
        {
            if (const auto report = m_event_faults.failed(now); report.log)
            {
                log_error("session", std::format("a network event failed and was skipped: {}",
                                                 core::fault_text(core::current_error(), report)));
            }
        }
        return m_session != nullptr; // apply() may have ended the session
    });
}

void CoopController::apply(const core::SessionEvent& event, double now)
{
    std::visit(
        [&](const auto& e) {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, core::ev::Welcomed>)
            {
                log_info("session", std::format("joined {} as player {}", host_address(), e.your_id));
                on_welcomed(e, now);
            }
            else if constexpr (std::is_same_v<T, core::ev::Rejected>)
            {
                log_error("session",
                          std::format("host refused: {} ({})", core::reject_reason_text(e.reason), e.message));
                leave_host(std::format("refused by the host: {}", refusal_text(e)), m_session->active(), now);
                note_version_reject(e.reason, now);
            }
            else if constexpr (std::is_same_v<T, core::ev::VersionRefused>)
            {
                on_version_refused(e, now);
            }
            else if constexpr (std::is_same_v<T, core::ev::BuildRefused>)
            {
                log_warn("session", std::format("refused {}: different game version (their game build {}, ours {})",
                                                e.name, e.joiner_build, e.host_build));
            }
            else if constexpr (std::is_same_v<T, core::ev::WorldRequested>)
            {
                serve_world(e.peer, e.name, now);
            }
            else if constexpr (std::is_same_v<T, core::ev::DlcMismatch>)
            {
                log_warn("session",
                         std::format("{} has a different DLC set ({} only on the host, {} only on the client)", e.name,
                                     e.only_host.size(), e.only_client.size()));
            }
            else if constexpr (std::is_same_v<T, core::ev::Truncated>)
            {
                log_warn("net", std::format("message type {} had a name or list too long to send and was cut short; "
                                            "the other side gets an incomplete copy",
                                            static_cast<int>(e.type)));
            }
            else if constexpr (std::is_same_v<T, core::ev::Ended>)
            {
                if (!e.reached_host)
                {
                    log_error("session",
                              m_net.using_steam()
                                  ? std::string("could not reach the host over Steam (is the host still in game?)")
                                  : std::format("could not reach the host at {} (wrong IP? host not hosting yet? "
                                                "firewall blocking UDP {}?)",
                                                host_address(), m_config.port));
                }
                on_session_ended(e, now);
            }
        },
        event);
}

} // namespace gsscoop::game
