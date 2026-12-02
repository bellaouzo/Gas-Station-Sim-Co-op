#include "SteamApi.h"

#include "SteamFns.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <format>

namespace gsscoop::platform::steam
{
namespace
{

Fns g_fns;
Interfaces g_interfaces;
bool g_available = false;

class Resolver
{
  public:
    explicit Resolver(HMODULE dll) : m_dll(dll) {}

    template <class F> void operator()(F& out, const char* name)
    {
        out = reinterpret_cast<F>(GetProcAddress(m_dll, name));
        if (out == nullptr && m_missing.empty())
        {
            m_missing = name;
        }
    }

    void* interface_from(const char* accessor)
    {
        void* (*get)() = nullptr;
        (*this)(get, accessor);
        void* iface = get != nullptr ? get() : nullptr;
        if (iface == nullptr && m_missing.empty())
        {
            m_missing = accessor;
        }
        return iface;
    }

    const std::string& missing() const { return m_missing; }

  private:
    HMODULE m_dll;
    std::string m_missing;
};

void resolve_core(Resolver& r, Fns& f)
{
    r(f.get_hsteam_user, "SteamAPI_GetHSteamUser");
    r(f.register_callback, "SteamAPI_RegisterCallback");
    r(f.unregister_callback, "SteamAPI_UnregisterCallback");
    r(f.register_call_result, "SteamAPI_RegisterCallResult");
    r(f.unregister_call_result, "SteamAPI_UnregisterCallResult");
    r(f.user_steam_id, "SteamAPI_ISteamUser_GetSteamID");
    r(f.persona_name, "SteamAPI_ISteamFriends_GetPersonaName");
    r(f.set_rich_presence, "SteamAPI_ISteamFriends_SetRichPresence");
    r(f.clear_rich_presence, "SteamAPI_ISteamFriends_ClearRichPresence");
    r(f.activate_overlay, "SteamAPI_ISteamFriends_ActivateGameOverlay");
    r(f.activate_invite_dialog, "SteamAPI_ISteamFriends_ActivateGameOverlayInviteDialog");
    r(f.friend_count, "SteamAPI_ISteamFriends_GetFriendCount");
    r(f.friend_by_index, "SteamAPI_ISteamFriends_GetFriendByIndex");
    r(f.friend_game_played, "SteamAPI_ISteamFriends_GetFriendGamePlayed");
    r(f.friend_name, "SteamAPI_ISteamFriends_GetFriendPersonaName");
    r(f.app_build_id, "SteamAPI_ISteamApps_GetAppBuildId");
    r(f.dlc_count, "SteamAPI_ISteamApps_GetDLCCount");
    r(f.dlc_by_index, "SteamAPI_ISteamApps_BGetDLCDataByIndex");
    r(f.dlc_installed, "SteamAPI_ISteamApps_BIsDlcInstalled");
    r(f.create_lobby, "SteamAPI_ISteamMatchmaking_CreateLobby");
    r(f.join_lobby, "SteamAPI_ISteamMatchmaking_JoinLobby");
    r(f.leave_lobby, "SteamAPI_ISteamMatchmaking_LeaveLobby");
    r(f.set_lobby_data, "SteamAPI_ISteamMatchmaking_SetLobbyData");
    r(f.lobby_data, "SteamAPI_ISteamMatchmaking_GetLobbyData");
    r(f.lobby_owner, "SteamAPI_ISteamMatchmaking_GetLobbyOwner");
    r(f.add_list_string_filter, "SteamAPI_ISteamMatchmaking_AddRequestLobbyListStringFilter");
    r(f.add_list_distance_filter, "SteamAPI_ISteamMatchmaking_AddRequestLobbyListDistanceFilter");
    r(f.add_list_count_filter, "SteamAPI_ISteamMatchmaking_AddRequestLobbyListResultCountFilter");
    r(f.request_lobby_list, "SteamAPI_ISteamMatchmaking_RequestLobbyList");
    r(f.lobby_by_index, "SteamAPI_ISteamMatchmaking_GetLobbyByIndex");
}

void resolve_networking(Resolver& r, Fns& f)
{
    r(f.init_relay_network_access, "SteamAPI_ISteamNetworkingUtils_InitRelayNetworkAccess");
    r(f.identity_set_steam_id, "SteamAPI_SteamNetworkingIdentity_SetSteamID");
    r(f.release_message, "SteamAPI_SteamNetworkingMessage_t_Release");
    r(f.listen_p2p, "SteamAPI_ISteamNetworkingSockets_CreateListenSocketP2P");
    r(f.connect_p2p, "SteamAPI_ISteamNetworkingSockets_ConnectP2P");
    r(f.accept, "SteamAPI_ISteamNetworkingSockets_AcceptConnection");
    r(f.close, "SteamAPI_ISteamNetworkingSockets_CloseConnection");
    r(f.close_listen_socket, "SteamAPI_ISteamNetworkingSockets_CloseListenSocket");
    r(f.send, "SteamAPI_ISteamNetworkingSockets_SendMessageToConnection");
    r(f.flush, "SteamAPI_ISteamNetworkingSockets_FlushMessagesOnConnection");
    r(f.receive_on_connection, "SteamAPI_ISteamNetworkingSockets_ReceiveMessagesOnConnection");
    r(f.create_poll_group, "SteamAPI_ISteamNetworkingSockets_CreatePollGroup");
    r(f.destroy_poll_group, "SteamAPI_ISteamNetworkingSockets_DestroyPollGroup");
    r(f.set_poll_group, "SteamAPI_ISteamNetworkingSockets_SetConnectionPollGroup");
    r(f.receive_on_poll_group, "SteamAPI_ISteamNetworkingSockets_ReceiveMessagesOnPollGroup");
    r(f.real_time_status, "SteamAPI_ISteamNetworkingSockets_GetConnectionRealTimeStatus");
    r(f.run_socket_callbacks, "SteamAPI_ISteamNetworkingSockets_RunCallbacks");
}

// the versions steam_api64.dll v155 exports
Interfaces resolve_interfaces(Resolver& r)
{
    Interfaces i;
    i.user = r.interface_from("SteamAPI_SteamUser_v021");
    i.friends = r.interface_from("SteamAPI_SteamFriends_v017");
    i.apps = r.interface_from("SteamAPI_SteamApps_v008");
    i.matchmaking = r.interface_from("SteamAPI_SteamMatchmaking_v009");
    i.sockets = r.interface_from("SteamAPI_SteamNetworkingSockets_SteamAPI_v012");
    i.utils = r.interface_from("SteamAPI_SteamNetworkingUtils_SteamAPI_v004");
    return i;
}

} // namespace

const Fns& fns()
{
    return g_fns;
}

const Interfaces& interfaces()
{
    return g_interfaces;
}

bool init(std::string& why)
{
    if (g_available)
    {
        return true;
    }
    HMODULE dll = GetModuleHandleW(L"steam_api64.dll");
    if (dll == nullptr)
    {
        why = "steam_api64.dll is not loaded";
        return false;
    }
    Resolver resolver(dll);
    Fns f;
    resolve_core(resolver, f);
    resolve_networking(resolver, f);
    if (!resolver.missing().empty())
    {
        why = std::format("steam_api64.dll has no {}", resolver.missing());
        return false;
    }
    if (f.get_hsteam_user() == 0)
    {
        why = "the game has not initialised Steam";
        return false;
    }
    const Interfaces i = resolve_interfaces(resolver);
    if (!resolver.missing().empty())
    {
        why = std::format("Steam returned no interface from {}", resolver.missing());
        return false;
    }
    g_fns = f;
    g_interfaces = i;
    g_available = true;
    return true;
}

bool available()
{
    return g_available;
}

void shutdown()
{
    g_available = false;
    g_fns = {};
    g_interfaces = {};
}

std::uint64_t local_steam_id()
{
    return g_available ? g_fns.user_steam_id(g_interfaces.user) : 0;
}

std::string persona_name()
{
    const char* name = g_available ? g_fns.persona_name(g_interfaces.friends) : nullptr;
    return name != nullptr ? name : "";
}

int app_build_id()
{
    return g_available ? g_fns.app_build_id(g_interfaces.apps) : 0;
}

std::vector<AppId> installed_dlcs()
{
    std::vector<AppId> out;
    if (!g_available)
    {
        return out;
    }
    const int count = g_fns.dlc_count(g_interfaces.apps);
    for (int i = 0; i < count; ++i)
    {
        AppId app{};
        bool on_store{};
        char name[128]{};
        if (g_fns.dlc_by_index(g_interfaces.apps, i, &app, &on_store, name, sizeof(name)) &&
            g_fns.dlc_installed(g_interfaces.apps, app))
        {
            out.push_back(app);
        }
    }
    return out;
}

void open_friends_overlay()
{
    if (g_available)
    {
        g_fns.activate_overlay(g_interfaces.friends, "Friends");
    }
}

std::vector<FriendInLobby> friends_in_lobbies(AppId app)
{
    constexpr int k_immediate_friends = 0x04;
    std::vector<FriendInLobby> out;
    if (!g_available)
    {
        return out;
    }
    const int count = g_fns.friend_count(g_interfaces.friends, k_immediate_friends);
    for (int i = 0; i < count; ++i)
    {
        const std::uint64_t id = g_fns.friend_by_index(g_interfaces.friends, i, k_immediate_friends);
        FriendGameInfo game{};
        if (!g_fns.friend_game_played(g_interfaces.friends, id, &game) || (game.game_id & 0xFFFFFF) != app ||
            game.lobby_id == 0)
        {
            continue;
        }
        const char* name = g_fns.friend_name(g_interfaces.friends, id);
        out.push_back({id, game.lobby_id, name ? name : ""});
    }
    return out;
}

void open_invite_dialog(std::uint64_t lobby_id)
{
    if (g_available && lobby_id != 0)
    {
        g_fns.activate_invite_dialog(g_interfaces.friends, lobby_id);
    }
}

bool set_rich_presence(const std::string& key, const std::string& value)
{
    return g_available && g_fns.set_rich_presence(g_interfaces.friends, key.c_str(), value.c_str());
}

void clear_rich_presence()
{
    if (g_available)
    {
        g_fns.clear_rich_presence(g_interfaces.friends);
    }
}

void init_relay_network_access()
{
    if (g_available)
    {
        g_fns.init_relay_network_access(g_interfaces.utils);
    }
}

SteamApiCall create_lobby(bool public_lobby, int max_members)
{
    const int type = public_lobby ? k_lobby_type_public : k_lobby_type_friends_only;
    return g_available ? g_fns.create_lobby(g_interfaces.matchmaking, type, max_members) : k_invalid_api_call;
}

SteamApiCall request_lobbies(const std::vector<std::pair<std::string, std::string>>& equal_to, int max_results)
{
    if (!g_available)
    {
        return k_invalid_api_call;
    }
    // filters apply to the next RequestLobbyList only
    for (const auto& [key, value] : equal_to)
    {
        g_fns.add_list_string_filter(g_interfaces.matchmaking, key.c_str(), value.c_str(), k_lobby_comparison_equal);
    }
    g_fns.add_list_distance_filter(g_interfaces.matchmaking, k_lobby_distance_worldwide);
    g_fns.add_list_count_filter(g_interfaces.matchmaking, max_results);
    return g_fns.request_lobby_list(g_interfaces.matchmaking);
}

std::uint64_t lobby_by_index(int index)
{
    return g_available ? g_fns.lobby_by_index(g_interfaces.matchmaking, index) : 0;
}

SteamApiCall join_lobby(std::uint64_t lobby_id)
{
    return g_available ? g_fns.join_lobby(g_interfaces.matchmaking, lobby_id) : k_invalid_api_call;
}

void leave_lobby(std::uint64_t lobby_id)
{
    if (g_available && lobby_id != 0)
    {
        g_fns.leave_lobby(g_interfaces.matchmaking, lobby_id);
    }
}

bool set_lobby_data(std::uint64_t lobby_id, const std::string& key, const std::string& value)
{
    return g_available && g_fns.set_lobby_data(g_interfaces.matchmaking, lobby_id, key.c_str(), value.c_str());
}

std::string lobby_data(std::uint64_t lobby_id, const std::string& key)
{
    const char* value = g_available ? g_fns.lobby_data(g_interfaces.matchmaking, lobby_id, key.c_str()) : nullptr;
    return value != nullptr ? value : "";
}

std::uint64_t lobby_owner(std::uint64_t lobby_id)
{
    return g_available ? g_fns.lobby_owner(g_interfaces.matchmaking, lobby_id) : 0;
}

bool register_callback(void* callback, int callback_id)
{
    if (!g_available)
    {
        return false;
    }
    g_fns.register_callback(callback, callback_id);
    return true;
}

void unregister_callback(void* callback)
{
    if (g_available)
    {
        g_fns.unregister_callback(callback);
    }
}

bool register_call_result(void* callback, SteamApiCall call)
{
    if (!g_available || call == k_invalid_api_call)
    {
        return false;
    }
    g_fns.register_call_result(callback, call);
    return true;
}

void unregister_call_result(void* callback, SteamApiCall call)
{
    if (g_available && call != k_invalid_api_call)
    {
        g_fns.unregister_call_result(callback, call);
    }
}

} // namespace gsscoop::platform::steam
