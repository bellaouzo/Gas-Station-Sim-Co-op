#pragma once
// The ImGui panel renders on the UE4SS GUI thread, so it only sees copies made here and talks back
// through queued commands that the game thread applies on its next tick.
#include "core/session/NetStats.h"
#include "core/Types.h"
#include "core/UiState.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace gsscoop::game
{

struct KeyRow
{
    std::string label;
    std::string key;   // as GSSCoop.ini spells it
    std::string clash; // who else uses it; empty when free
};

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
    std::string colour;    // Colour in GSSCoop.ini, as written
    std::string character; // Character in GSSCoop.ini, as written
    std::string join_address;
    std::string room_code;
    std::string transport; // Auto, Steam or Direct, as in the ini
    std::string versions;
    std::string build_warning; // empty on the tested game build
    std::string log_setting;   // ExtraLogging, as parsed
    core::NetCount net_in;
    core::NetCount net_out;
    std::vector<core::NetTypeStats> net_rows;
    std::uint64_t send_failures{};
    std::vector<KeyRow> keys; // in platform::KeyAction order
    int capturing_key{-1};    // the row waiting for a key, or -1
    std::string keys_note;
    std::string update_text;
    bool update_warning{};
    std::string update_button; // empty: nothing to install
    std::optional<float> update_progress;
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
struct SetColour
{
    std::string name;
};
struct SetCharacter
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
struct DumpState
{
};
struct CaptureKey
{
    int action{}; // a platform::KeyAction
};
struct CancelCapture
{
};
struct ResetKeys
{
};
struct InstallUpdate
{
};
} // namespace cmd

using UiCommand =
    std::variant<cmd::Host, cmd::Join, cmd::JoinCode, cmd::Leave, cmd::Invite, cmd::Kick, cmd::SetName, cmd::SetColour,
                 cmd::SetCharacter, cmd::SetJoinAddress, cmd::SetRoomCode, cmd::SetTransport, cmd::OpenLogs,
                 cmd::DumpState, cmd::CaptureKey, cmd::CancelCapture, cmd::ResetKeys, cmd::InstallUpdate>;

class UiBridge
{
  public:
    void publish(UiSnapshot snapshot)
    {
        std::lock_guard lock(m_mutex);
        m_snapshot = std::move(snapshot);
    }

    // The tab reads this only while it is drawn.
    UiSnapshot snapshot() const
    {
        m_read_at.store(clock_ms(), std::memory_order_relaxed);
        std::lock_guard lock(m_mutex);
        return m_snapshot;
    }

    // The tab was drawn in the last few seconds, so a new snapshot is worth building.
    bool watched() const { return clock_ms() - m_read_at.load(std::memory_order_relaxed) < k_watched_ms; }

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
    static constexpr std::int64_t k_watched_ms = 3000;

    static std::int64_t clock_ms()
    {
        using namespace std::chrono;
        return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    }

    mutable std::atomic<std::int64_t> m_read_at{-k_watched_ms};
    mutable std::mutex m_mutex;
    UiSnapshot m_snapshot;
    std::vector<UiCommand> m_commands;
};

} // namespace gsscoop::game
