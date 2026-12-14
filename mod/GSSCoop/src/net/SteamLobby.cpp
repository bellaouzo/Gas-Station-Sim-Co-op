#include "SteamLobby.h"

#include "core/session/RoomCode.h"
#include "core/update/VersionAdvice.h"
#include "core/Version.h"
#include "platform/steam/SteamApi.h"
#include "platform/steam/SteamCallbacks.h"

#include <cstring>
#include <format>
#include <limits>
#include <utility>

namespace gsscoop::net
{
namespace
{

namespace steam = platform::steam;

template <class Char> std::vector<std::basic_string_view<Char>> split_args(std::basic_string_view<Char> text)
{
    std::vector<std::basic_string_view<Char>> out;
    std::size_t i = 0;
    while (i < text.size())
    {
        if (text[i] == Char(' ') || text[i] == Char('\t'))
        {
            ++i;
            continue;
        }
        const bool quoted = text[i] == Char('"');
        const std::size_t start = quoted ? i + 1 : i;
        std::size_t end = start;
        while (end < text.size() &&
               (quoted ? text[end] != Char('"') : text[end] != Char(' ') && text[end] != Char('\t')))
        {
            ++end;
        }
        out.push_back(text.substr(start, end - start));
        i = end + 1;
    }
    return out;
}

template <class Char> bool equals_ascii(std::basic_string_view<Char> text, std::string_view ascii)
{
    if (text.size() != ascii.size())
    {
        return false;
    }
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] != static_cast<Char>(ascii[i]))
        {
            return false;
        }
    }
    return true;
}

template <class Char> std::optional<std::uint64_t> parse_id(std::basic_string_view<Char> text)
{
    if (text.empty() || text.size() > 20)
    {
        return std::nullopt;
    }
    std::uint64_t value = 0;
    for (const Char c : text)
    {
        if (c < Char('0') || c > Char('9'))
        {
            return std::nullopt;
        }
        const auto digit = static_cast<std::uint64_t>(c - Char('0'));
        if (value > (std::numeric_limits<std::uint64_t>::max() - digit) / 10)
        {
            return std::nullopt;
        }
        value = value * 10 + digit;
    }
    return value != 0 ? std::optional(value) : std::nullopt;
}

template <class Char> std::optional<std::uint64_t> find_lobby_arg(std::basic_string_view<Char> text)
{
    const auto args = split_args(text);
    for (std::size_t i = 0; i + 1 < args.size(); ++i)
    {
        if (equals_ascii(args[i], "+connect_lobby") || equals_ascii(args[i], SteamLobby::k_connect_arg))
        {
            if (const auto id = parse_id(args[i + 1]))
            {
                return id;
            }
        }
    }
    return std::nullopt;
}

constexpr std::uint32_t k_enter_doesnt_exist = 2;

std::string enter_failure(std::uint32_t response)
{
    switch (response)
    {
    case k_enter_doesnt_exist:
        return "that session no longer exists";
    case 3:
        return "you are not allowed to join that session";
    case 4:
        return "that session is full";
    case 6:
        return "you are banned from that session";
    case 7:
        return "limited Steam accounts cannot join lobbies";
    case 10:
    case 11:
        return "one of you has blocked the other on Steam";
    default:
        return std::format("Steam would not let you into the lobby (response {})", response);
    }
}

} // namespace

SteamLobby::SteamLobby(platform::SteamCallbacks& callbacks) : m_callbacks(callbacks)
{
    m_invite_handle = m_callbacks.listen<steam::GameLobbyJoinRequested>(
        [this](const steam::GameLobbyJoinRequested& request) { on_invite(request.lobby_id); });
    m_presence_handle = m_callbacks.listen<steam::GameRichPresenceJoinRequested>(
        [this](const steam::GameRichPresenceJoinRequested& request) {
            on_rich_presence_join(std::string_view(request.connect, strnlen(request.connect, sizeof(request.connect))));
        });
    m_member_handle = m_callbacks.listen<steam::LobbyChatUpdate>(
        [this](const steam::LobbyChatUpdate& update) { on_member_change(update); });
}

SteamLobby::~SteamLobby()
{
    leave();
    m_callbacks.unlisten(m_invite_handle);
    m_callbacks.unlisten(m_presence_handle);
    m_callbacks.unlisten(m_member_handle);
}

bool SteamLobby::create(int max_members, std::string room, bool by_code)
{
    leave();
    m_room = std::move(room);
    m_by_code = by_code && !core::normalize_room_code(m_room).empty();
    const steam::SteamApiCall call = steam::create_lobby(m_by_code, max_members);
    const bool started = m_callbacks.await_result<steam::LobbyCreated>(
        call, [this](const steam::LobbyCreated& created, bool io_failure) { on_lobby_created(created, io_failure); });
    if (started)
    {
        m_pending_call = call;
        m_creating = true;
    }
    return started;
}

bool SteamLobby::join(std::uint64_t lobby_id)
{
    leave();
    if (lobby_id == 0)
    {
        return false;
    }
    const steam::SteamApiCall call = steam::join_lobby(lobby_id);
    const bool started = m_callbacks.await_result<steam::LobbyEnter>(
        call, [this](const steam::LobbyEnter& enter, bool io_failure) { on_lobby_entered(enter, io_failure); });
    if (started)
    {
        m_pending_call = call;
        m_joining = lobby_id;
    }
    return started;
}

bool SteamLobby::find(std::string code)
{
    leave();
    code = core::normalize_room_code(code);
    if (code.empty())
    {
        return false;
    }
    const steam::SteamApiCall call = steam::request_lobbies(
        {{k_code_key, core::room_code_key(code)}, {k_proto_key, std::to_string(core::k_protocol_version)}}, 1);
    const bool started = m_callbacks.await_result<steam::LobbyMatchList>(
        call, [this](const steam::LobbyMatchList& list, bool io_failure) { on_lobby_list(list, io_failure); });
    if (started)
    {
        m_pending_call = call;
        m_searching = std::move(code);
    }
    return started;
}

void SteamLobby::on_lobby_list(const steam::LobbyMatchList& list, bool io_failure)
{
    if (m_searching.empty())
    {
        return;
    }
    std::string code = std::exchange(m_searching, {});
    m_pending_call = steam::k_invalid_api_call;
    const std::uint64_t lobby_id = !io_failure && list.lobbies_matching > 0 ? steam::lobby_by_index(0) : 0;
    if (lobby_id == 0)
    {
        m_events.emplace_back(lobby_ev::JoinFailed{io_failure
                                                       ? std::string("Steam could not search for the room code")
                                                       : std::format("no game is hosting with room code {}", code)});
        return;
    }
    if (!join(lobby_id))
    {
        m_events.emplace_back(lobby_ev::JoinFailed{"Steam could not join that game"});
        return;
    }
    m_join_room = std::move(code);
}

void SteamLobby::invite() const
{
    steam::open_invite_dialog(m_lobby);
}

void SteamLobby::leave()
{
    if (m_pending_call != steam::k_invalid_api_call)
    {
        m_callbacks.cancel(std::exchange(m_pending_call, steam::k_invalid_api_call));
    }
    if (m_lobby != 0)
    {
        steam::leave_lobby(std::exchange(m_lobby, 0));
    }
    steam::clear_rich_presence();
    m_host = 0;
    m_hosting = false;
    m_creating = false;
    m_joining = 0;
    m_searching.clear();
    m_join_room.clear();
}

std::vector<LobbyEvent> SteamLobby::take_events()
{
    return std::exchange(m_events, {});
}

std::optional<std::uint64_t> SteamLobby::lobby_from_command_line(std::wstring_view command_line)
{
    return find_lobby_arg(command_line);
}

std::optional<std::uint64_t> SteamLobby::lobby_from_connect_string(std::string_view connect)
{
    return find_lobby_arg(connect);
}

LobbyEvent SteamLobby::judge_join(std::uint64_t lobby_id, std::uint32_t response, std::string_view proto,
                                  std::string_view host, std::uint64_t owner, std::string_view room,
                                  std::string_view host_mod)
{
    if (response != steam::k_chat_room_enter_success)
    {
        return lobby_ev::JoinFailed{enter_failure(response), response == k_enter_doesnt_exist};
    }
    if (proto.empty())
    {
        return lobby_ev::JoinFailed{"that lobby is not a co-op session"};
    }
    if (proto != std::to_string(core::k_protocol_version))
    {
        return lobby_ev::JoinFailed{core::lobby_version_text(proto, core::k_protocol_version, host_mod)};
    }
    const std::uint64_t host_id = parse_id(host).value_or(owner);
    if (host_id == 0)
    {
        return lobby_ev::JoinFailed{"the lobby does not say who is hosting"};
    }
    return lobby_ev::JoinReady{host_id, lobby_id, std::string(room)};
}

bool SteamLobby::host_left(const steam::LobbyChatUpdate& update, std::uint64_t joined_lobby, std::uint64_t host)
{
    constexpr std::uint32_t k_gone =
        steam::k_member_left | steam::k_member_disconnected | steam::k_member_kicked | steam::k_member_banned;
    return joined_lobby != 0 && host != 0 && update.lobby_id == joined_lobby && update.user_changed == host &&
           (update.state_change & k_gone) != 0;
}

void SteamLobby::on_member_change(const steam::LobbyChatUpdate& update)
{
    if (!m_hosting && host_left(update, m_lobby, m_host))
    {
        m_host = 0; // once
        m_events.emplace_back(lobby_ev::HostLeft{m_lobby});
    }
}

void SteamLobby::on_lobby_created(const steam::LobbyCreated& created, bool io_failure)
{
    if (!m_creating)
    {
        return;
    }
    m_creating = false;
    m_pending_call = steam::k_invalid_api_call;
    if (io_failure || created.result != steam::k_result_ok || created.lobby_id == 0)
    {
        m_events.emplace_back(lobby_ev::HostFailed{
            std::format("Steam could not create the lobby (result {})", io_failure ? -1 : created.result)});
        return;
    }
    m_lobby = created.lobby_id;
    m_hosting = true;
    publish(m_lobby);
    m_events.emplace_back(lobby_ev::Hosting{m_lobby});
}

void SteamLobby::publish(std::uint64_t lobby_id)
{
    steam::set_lobby_data(lobby_id, k_proto_key, std::to_string(core::k_protocol_version));
    steam::set_lobby_data(lobby_id, k_mod_key, core::k_mod_version);
    steam::set_lobby_data(lobby_id, k_host_key, std::to_string(steam::local_steam_id()));
    if (m_by_code)
    {
        steam::set_lobby_data(lobby_id, k_code_key, core::room_code_key(m_room));
    }
    else
    {
        steam::set_lobby_data(lobby_id, k_room_key, m_room);
    }
    steam::set_rich_presence("status", "Hosting co-op");
    steam::set_rich_presence("connect", std::format("{} {}", k_connect_arg, lobby_id));
}

void SteamLobby::on_lobby_entered(const steam::LobbyEnter& enter, bool io_failure)
{
    const std::uint64_t lobby_id = m_joining;
    if (lobby_id == 0)
    {
        return;
    }
    m_joining = 0;
    m_pending_call = steam::k_invalid_api_call;
    if (io_failure)
    {
        m_events.emplace_back(lobby_ev::JoinFailed{"Steam could not reach the lobby"});
        return;
    }
    const std::string typed = std::exchange(m_join_room, {});
    LobbyEvent event = judge_join(lobby_id, enter.response, steam::lobby_data(lobby_id, k_proto_key),
                                  steam::lobby_data(lobby_id, k_host_key), steam::lobby_owner(lobby_id),
                                  typed.empty() ? steam::lobby_data(lobby_id, k_room_key) : typed,
                                  steam::lobby_data(lobby_id, k_mod_key));
    if (const auto* ready = std::get_if<lobby_ev::JoinReady>(&event))
    {
        m_lobby = lobby_id;
        m_host = ready->host_steam_id;
    }
    else if (enter.response == steam::k_chat_room_enter_success)
    {
        steam::leave_lobby(lobby_id); // we got in but cannot play there
    }
    m_events.push_back(std::move(event));
}

void SteamLobby::on_invite(std::uint64_t lobby_id)
{
    if (lobby_id != 0)
    {
        m_events.emplace_back(lobby_ev::InviteAccepted{lobby_id});
    }
}

void SteamLobby::on_rich_presence_join(std::string_view connect)
{
    if (const auto lobby_id = lobby_from_connect_string(connect))
    {
        m_events.emplace_back(lobby_ev::InviteAccepted{*lobby_id});
    }
}

} // namespace gsscoop::net
