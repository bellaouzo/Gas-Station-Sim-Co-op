#pragma once
// The ImGui panel renders on the UE4SS GUI thread, so it only sees copies made here and talks back
// through queued commands that the game thread applies on its next tick.
#include "core/Types.h"
#include "core/UiState.h"

#include <mutex>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace gsscoop::game
{

struct UiSnapshot
{
    std::string status_line;
    core::UiState::Mode mode{core::UiState::Mode::Off};
    bool in_session{};
    bool is_host{};
    bool steam_available{};
    bool can_invite{};
    std::vector<core::PlayerView> players;
    std::vector<std::string> toasts;
    std::string player_name;
    std::string join_address;
    std::string room_code;
    std::string transport;  // Auto, Steam or Direct, as in the ini
    std::string versions;
};

namespace cmd
{
struct Host
{
    bool by_code{};
};
struct JoinCode
{
    std::string code;
};
struct Join
{
};
struct Leave
{
};
struct Invite
{
};
struct Kick
{
    core::PlayerId id{};
};
struct SetName
{
    std::string name;
};
struct SetJoinAddress
{
    std::string address;
};
struct SetRoomCode
{
    std::string code;
};
struct SetTransport
{
    std::string kind;
};
struct OpenLogs
{
};
} // namespace cmd

using UiCommand = std::variant<cmd::Host, cmd::Join, cmd::JoinCode, cmd::Leave, cmd::Invite, cmd::Kick, cmd::SetName,
                               cmd::SetJoinAddress, cmd::SetRoomCode, cmd::SetTransport, cmd::OpenLogs>;

class UiBridge
{
  public:
    void publish(UiSnapshot snapshot)
    {
        std::lock_guard lock(m_mutex);
        m_snapshot = std::move(snapshot);
    }

    UiSnapshot snapshot() const
    {
        std::lock_guard lock(m_mutex);
        return m_snapshot;
    }

    void push(UiCommand command)
    {
        std::lock_guard lock(m_mutex);
        m_commands.push_back(std::move(command));
    }

    std::vector<UiCommand> take_commands()
    {
        std::lock_guard lock(m_mutex);
        return std::exchange(m_commands, {});
    }

  private:
    mutable std::mutex m_mutex;
    UiSnapshot m_snapshot;
    std::vector<UiCommand> m_commands;
};

} // namespace gsscoop::game
