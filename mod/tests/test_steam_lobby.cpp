#include "Check.h"
#include "core/Version.h"
#include "net/SteamLobby.h"
#include "platform/steam/SteamApi.h"
#include "platform/steam/SteamCallbacks.h"

#include <cstring>
#include <string>
#include <variant>

using namespace gsscoop;
using net::SteamLobby;
namespace lobby_ev = net::lobby_ev;

namespace
{

const std::string k_proto = std::to_string(core::k_protocol_version);

} // namespace

TEST(lobby_from_command_line)
{
    CHECK(SteamLobby::lobby_from_command_line(
              L"\"D:\\Steam Library\\GSS2-Win64-Shipping.exe\" +connect_lobby 109775241234567890") ==
          std::optional<std::uint64_t>(109775241234567890ull));
    CHECK(SteamLobby::lobby_from_command_line(L"game.exe -log +gsscoop_lobby 42 -windowed") ==
          std::optional<std::uint64_t>(42));
    CHECK(!SteamLobby::lobby_from_command_line(L"game.exe +connect_lobby"));
    CHECK(!SteamLobby::lobby_from_command_line(L"game.exe +connect_lobby abc"));
    CHECK(!SteamLobby::lobby_from_command_line(L"game.exe +connect_lobby 0"));
    CHECK(!SteamLobby::lobby_from_command_line(L"game.exe +connect_lobby 99999999999999999999"));
    CHECK(!SteamLobby::lobby_from_command_line(L"game.exe connect_lobby 5"));
}

TEST(lobby_from_rich_presence_connect)
{
    CHECK(SteamLobby::lobby_from_connect_string("+gsscoop_lobby 109775241234567890") ==
          std::optional<std::uint64_t>(109775241234567890ull));
    CHECK(!SteamLobby::lobby_from_connect_string(""));
    CHECK(!SteamLobby::lobby_from_connect_string("+connect 1.2.3.4:7777"));
}

TEST(lobby_judge_join)
{
    using platform::steam::k_chat_room_enter_success;
    auto ready = SteamLobby::judge_join(5, k_chat_room_enter_success, k_proto, "76561198000000001", 77, "Pumps42");
    const auto* r = std::get_if<lobby_ev::JoinReady>(&ready);
    CHECK(r != nullptr && r->host_steam_id == 76561198000000001ull && r->lobby_id == 5 && r->room == "Pumps42");

    auto by_owner = SteamLobby::judge_join(5, k_chat_room_enter_success, k_proto, "", 77, "");
    const auto* o = std::get_if<lobby_ev::JoinReady>(&by_owner);
    CHECK(o != nullptr && o->host_steam_id == 77 && o->room.empty());

    auto full = SteamLobby::judge_join(5, 4, k_proto, "1", 1, "");
    const auto* f = std::get_if<lobby_ev::JoinFailed>(&full);
    CHECK(f != nullptr && f->reason.find("full") != std::string::npos);
    CHECK(f != nullptr && !f->gone);
    auto gone = SteamLobby::judge_join(5, 2, k_proto, "1", 1, "");
    const auto* g = std::get_if<lobby_ev::JoinFailed>(&gone);
    CHECK(g != nullptr && g->gone);

    CHECK(std::holds_alternative<lobby_ev::JoinFailed>(SteamLobby::judge_join(5, 1, "", "1", 1, "")));
    CHECK(std::holds_alternative<lobby_ev::JoinFailed>(SteamLobby::judge_join(5, 1, "1", "1", 1, "")));
    CHECK(std::holds_alternative<lobby_ev::JoinFailed>(SteamLobby::judge_join(5, 1, k_proto, "", 0, "")));

    const auto newer_host = std::to_string(core::k_protocol_version + 1);
    auto old_us = SteamLobby::judge_join(5, k_chat_room_enter_success, newer_host, "1", 1, "", "0.9.0");
    const auto* o2 = std::get_if<lobby_ev::JoinFailed>(&old_us);
    CHECK(o2 != nullptr && o2->reason.find("newer GSSCoop") != std::string::npos &&
          o2->reason.find("0.9.0") != std::string::npos);
}

TEST(lobby_host_left_judgement)
{
    namespace steam = platform::steam;
    constexpr std::uint64_t lobby = 5;
    constexpr std::uint64_t host = 76561198000000001ull;
    constexpr std::uint64_t other = 76561198000000002ull;
    const auto update = [](std::uint64_t in, std::uint64_t user, std::uint32_t change) {
        return steam::LobbyChatUpdate{in, user, user, change};
    };
    CHECK(SteamLobby::host_left(update(lobby, host, steam::k_member_left), lobby, host));
    CHECK(SteamLobby::host_left(update(lobby, host, steam::k_member_disconnected), lobby, host));
    CHECK(SteamLobby::host_left(update(lobby, host, steam::k_member_kicked), lobby, host));
    CHECK(SteamLobby::host_left(update(lobby, host, steam::k_member_banned), lobby, host));
    CHECK(!SteamLobby::host_left(update(lobby, host, steam::k_member_entered), lobby, host));
    CHECK(!SteamLobby::host_left(update(lobby, other, steam::k_member_left), lobby, host));
    CHECK(!SteamLobby::host_left(update(6, host, steam::k_member_left), lobby, host));
    CHECK(!SteamLobby::host_left(update(lobby, host, steam::k_member_left), 0, host));
    CHECK(!SteamLobby::host_left(update(lobby, 0, steam::k_member_left), lobby, 0));
}

TEST(lobby_member_changes_outside_a_joined_lobby_are_ignored)
{
    platform::SteamCallbacks callbacks;
    SteamLobby lobby(callbacks);
    platform::steam::LobbyChatUpdate update{5, 77, 77, platform::steam::k_member_left};
    callbacks.enqueue(update.k_callback_id, 0, false, &update, sizeof(update));
    callbacks.drain();
    CHECK(lobby.take_events().empty());
    CHECK(lobby.joined_host() == 0);
}

TEST(lobby_invites_become_events)
{
    platform::SteamCallbacks callbacks;
    SteamLobby lobby(callbacks);

    platform::steam::GameLobbyJoinRequested invite{};
    invite.lobby_id = 123;
    callbacks.enqueue(invite.k_callback_id, 0, false, &invite, sizeof(invite));
    platform::steam::GameRichPresenceJoinRequested join{};
    std::memcpy(join.connect, "+gsscoop_lobby 456", 19);
    callbacks.enqueue(join.k_callback_id, 0, false, &join, sizeof(join));
    callbacks.drain();

    const auto events = lobby.take_events();
    CHECK(events.size() == 2);
    const auto* a = events.size() == 2 ? std::get_if<lobby_ev::InviteAccepted>(&events[0]) : nullptr;
    const auto* b = events.size() == 2 ? std::get_if<lobby_ev::InviteAccepted>(&events[1]) : nullptr;
    CHECK(a != nullptr && a->lobby_id == 123);
    CHECK(b != nullptr && b->lobby_id == 456);
}

TEST(lobby_ignores_results_it_did_not_ask_for)
{
    platform::SteamCallbacks callbacks;
    SteamLobby lobby(callbacks);
    lobby.on_lobby_entered(platform::steam::LobbyEnter{9, 0, false, 1}, false);
    lobby.on_lobby_created(platform::steam::LobbyCreated{1, 9}, false);
    lobby.on_lobby_list(platform::steam::LobbyMatchList{1}, false);
    CHECK(lobby.take_events().empty());
    CHECK(lobby.lobby_id() == 0 && !lobby.hosting());
}

TEST(lobby_needs_steam)
{
    if (platform::steam::available())
    {
        return;
    }
    platform::SteamCallbacks callbacks;
    SteamLobby lobby(callbacks);
    CHECK(!lobby.create(4, "", false));
    CHECK(!lobby.find("K7P2QX"));
    CHECK(!lobby.join(123));
    CHECK(!callbacks.await_result(1, 513, 16, [](const void*, bool) {}));
}

TEST(steam_callbacks_unlisten_and_unknown_results)
{
    platform::SteamCallbacks callbacks;
    int hits = 0;
    const int handle = callbacks.listen(333, 16, [&](const void*) { ++hits; });
    const std::uint8_t payload[16]{};
    callbacks.enqueue(333, 0, false, payload, sizeof(payload));
    callbacks.enqueue(513, 99, false, payload, sizeof(payload));
    callbacks.drain();
    CHECK(hits == 1);
    callbacks.unlisten(handle);
    callbacks.enqueue(333, 0, false, payload, sizeof(payload));
    callbacks.drain();
    CHECK(hits == 1);
}
