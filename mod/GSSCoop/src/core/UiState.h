#pragma once
// What the overlay and the panel show. Not thread safe: the game layer copies it under its own lock.
#include "Types.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gsscoop::core
{

enum class ToastKind
{
    Info,
    Join,
    Leave,
    Warning,
    Error,
};

struct ToastView
{
    std::string text;
    ToastKind kind{ToastKind::Info};
    double age{};
    double lifetime{};
    double fade_out{}; // the last part of the lifetime is spent fading
};

class UiState
{
  public:
    enum class Mode
    {
        Off,
        Hosting,
        Joining,
        Connected,
        Ended,
    };

    enum class TransportKind
    {
        Enet,
        Steam,
    };

    enum class JoinStage
    {
        FindingRoom, // Steam is looking up the room code or the friend's lobby
        Connecting,
        AskingWorld,
        Downloading,
        Loading,
        HostIntro, // the host is still in its new-game intro; its world follows
        OwnIntro,  // this player's own intro plays first
    };

    struct Status
    {
        Mode mode{Mode::Off};
        TransportKind kind{TransportKind::Enet};
        int players{};
        std::string target; // joining: who we join
        JoinStage stage{JoinStage::Connecting};
        std::optional<float> progress;     // downloading, 0 to 1
        std::uint32_t received{}, total{}; // downloading, in bytes
        int wait_seconds{};                // HostIntro: about how long, 0 if unknown
        std::string reason;                // ended
        std::string room_code;             // hosting with a code

        bool operator==(const Status&) const = default;
    };

    // The status bar's pieces. Empty strings are left out.
    struct StatusView
    {
        Mode mode{Mode::Off};
        std::string primary, secondary, tertiary;
        std::optional<float> progress;
        bool busy{};
        std::string room_code;
    };

    // One line for the main menu, where the HUD isn't drawn: the join in progress, else the newest message.
    struct MenuLine
    {
        std::string text;
        ToastKind kind{ToastKind::Info};
        bool busy{};       // a join is running, so no other may start
        bool can_cancel{}; // still connecting or downloading
    };

    static constexpr std::size_t k_max_toasts = 4;
    static constexpr double k_menu_problem_seconds = 20.0; // warnings and errors stay this long on the menu
    static constexpr double k_fade_out = 0.3;
    static constexpr double k_cut_fade = 0.15; // an overflowing toast fades out this fast
    static double toast_seconds(ToastKind kind);

    void set_status(Status status) { m_status = std::move(status); }
    std::string status_line() const;
    StatusView status_view() const;
    MenuLine menu_line(double now) const;
    Mode mode() const { return m_status.mode; }
    const Status& status() const { return m_status; }

    void toast(std::string text, double now, ToastKind kind = ToastKind::Info);
    std::vector<ToastView> visible_toasts(double now) const;
    std::vector<std::string> toast_texts(double now) const;

    void set_players(std::vector<PlayerView> players) { m_players = std::move(players); }
    const std::vector<PlayerView>& players() const { return m_players; }

  private:
    struct Toast
    {
        std::string text;
        ToastKind kind{};
        double shown_at{};
        double expires_at{};
        double fade_out{};
        bool leaving{};
    };

    Status m_status;
    std::vector<Toast> m_toasts; // oldest first
    std::vector<PlayerView> m_players;
};

} // namespace gsscoop::core
