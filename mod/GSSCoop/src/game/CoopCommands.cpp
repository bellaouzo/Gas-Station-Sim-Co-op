#include "common/Ini.h"
#include "common/Platform.h"
#include "CoopController.h"
#include "game/engine/Log.h"

#include <format>
#include <type_traits>
#include <variant>

namespace gsscoop::game
{

void CoopController::handle_keys(double now)
{
    using platform::KeyAction;
    auto actions = m_keys.tick(now);
    if (m_sync.chat().box_open())
    {
        actions.clear(); // the keys are being typed into the chat box
    }
    for (const auto action : actions)
    {
        switch (action)
        {
        case KeyAction::Host:
            m_host_requested = true;
            break;
        case KeyAction::Join:
            m_join_requested = true;
            break;
        case KeyAction::WriteState:
            m_dump_requested = true;
            break;
        case KeyAction::PlayerList:
            break;
        case KeyAction::Mark:
            m_sync.request_marker();
            break;
        case KeyAction::Chat:
            m_sync.chat().request_open(m_keys.binds()[KeyAction::Chat]);
            break;
        }
    }
    m_ui.set_list_key(m_keys.binds()[KeyAction::PlayerList]);
}

void CoopController::handle_requests(double now)
{
    if (m_dump_requested.exchange(false))
    {
        dump_state(now);
    }
    const bool host = m_host_requested.exchange(false);
    const bool join = m_join_requested.exchange(false);
    if (!host && !join)
    {
        return;
    }
    if (m_world_join.busy() || m_session)
    {
        leave("left by key press", now);
        return;
    }
    start(host ? core::Role::Host : core::Role::Client, now);
}

void CoopController::handle_commands(double now)
{
    const auto save = [&](const wchar_t* section, const wchar_t* key, const std::string& value) {
        if (!platform::ini_write(m_config.path, section, key, value))
        {
            log_warn("config", "could not save " + narrow(key) + " to GSSCoop.ini");
        }
    };
    for (auto& command : m_ui.bridge().take_commands())
    {
        std::visit(
            [&](auto& c) {
                using T = std::decay_t<decltype(c)>;
                if constexpr (std::is_same_v<T, cmd::Host>)
                {
                    if (!m_session)
                    {
                        start(core::Role::Host, now, c.by_code);
                    }
                }
                else if constexpr (std::is_same_v<T, cmd::JoinCode>)
                {
                    join_by_code(c.code, now);
                }
                else if constexpr (std::is_same_v<T, cmd::Join>)
                {
                    if (!m_session && !find_hosting_friend(now))
                    {
                        start(core::Role::Client, now);
                    }
                }
                else if constexpr (std::is_same_v<T, cmd::Leave>)
                {
                    leave("left from the co-op tab", now);
                }
                else if constexpr (std::is_same_v<T, cmd::Invite>)
                {
                    m_net.invite();
                }
                else if constexpr (std::is_same_v<T, cmd::Kick>)
                {
                    if (m_session && m_session->kick(c.id))
                    {
                        log_info("session", std::format("kicked player {}", c.id));
                    }
                }
                else if constexpr (std::is_same_v<T, cmd::SetName>)
                {
                    m_config.player_name = c.name;
                    save(L"Player", L"Name", c.name);
                }
                else if constexpr (std::is_same_v<T, cmd::SetColour>)
                {
                    m_config.colour = c.name;
                    save(L"Player", L"Colour", c.name);
                }
                else if constexpr (std::is_same_v<T, cmd::SetCharacter>)
                {
                    m_config.character = c.name;
                    save(L"Player", L"Character", c.name);
                }
                else if constexpr (std::is_same_v<T, cmd::SetJoinAddress>)
                {
                    m_config.join_address = c.address;
                    save(L"Connection", L"HostAddress", c.address);
                }
                else if constexpr (std::is_same_v<T, cmd::SetRoomCode>)
                {
                    m_config.room_code = c.code;
                    save(L"Connection", L"RoomCode", c.code);
                }
                else if constexpr (std::is_same_v<T, cmd::SetTransport>)
                {
                    m_config.transport = c.kind;
                    m_net.set_pref(transport_pref(c.kind));
                    save(L"Connection", L"Method", c.kind);
                }
                else if constexpr (std::is_same_v<T, cmd::OpenLogs>)
                {
                    platform::open_folder(m_config.path.parent_path().parent_path());
                }
                else if constexpr (std::is_same_v<T, cmd::DumpState>)
                {
                    dump_state(now);
                }
                else if constexpr (std::is_same_v<T, cmd::CaptureKey>)
                {
                    if (c.action >= 0 && c.action < static_cast<int>(platform::k_key_action_count))
                    {
                        m_keys.start_capture(static_cast<platform::KeyAction>(c.action), now);
                    }
                }
                else if constexpr (std::is_same_v<T, cmd::CancelCapture>)
                {
                    m_keys.cancel_capture();
                }
                else if constexpr (std::is_same_v<T, cmd::ResetKeys>)
                {
                    m_keys.reset_defaults();
                }
                else if constexpr (std::is_same_v<T, cmd::InstallUpdate>)
                {
                    install_update();
                }
            },
            command);
    }
}

} // namespace gsscoop::game
