#pragma once
// The game initialises Steam and runs its callbacks itself. We only borrow the steam_api64.dll it loaded.
// Call everything here from the game thread. Each call is a harmless no-op while available() is false.
#include "SteamTypes.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace gsscoop::platform::steam
{

// Succeeds once the dll is loaded, every export we need resolves and the game has a Steam user.
// Safe to call again later if it failed because the game had not set Steam up yet.
bool init(std::string& why);
bool available();
// forgets the function table; Steam itself stays up because the game owns it
void shutdown();

std::uint64_t local_steam_id();
std::string persona_name();
int app_build_id();
std::vector<AppId> installed_dlcs();

void open_friends_overlay();

struct FriendInLobby
{
    std::uint64_t steam_id{};
    std::uint64_t lobby_id{};
    std::string name;
};
// friends playing this app who are in a lobby we can see; whether it is a GSSCoop lobby is checked on join
std::vector<FriendInLobby> friends_in_lobbies(AppId app);
void open_invite_dialog(std::uint64_t lobby_id);
bool set_rich_presence(const std::string& key, const std::string& value);
void clear_rich_presence();
void init_relay_network_access();

// friends-only, or public so a room code search can find it
SteamApiCall create_lobby(bool public_lobby, int max_members);
// lobbies of this app anywhere in the world whose data equals each key/value; LobbyMatchList follows
SteamApiCall request_lobbies(const std::vector<std::pair<std::string, std::string>>& equal_to, int max_results);
// valid after LobbyMatchList, for index < lobbies_matching
std::uint64_t lobby_by_index(int index);
SteamApiCall join_lobby(std::uint64_t lobby_id);
void leave_lobby(std::uint64_t lobby_id);
bool set_lobby_data(std::uint64_t lobby_id, const std::string& key, const std::string& value);
std::string lobby_data(std::uint64_t lobby_id, const std::string& key);
std::uint64_t lobby_owner(std::uint64_t lobby_id);

// callback must point at a CCallbackBase-compatible object (see SteamCallbacks.cpp)
bool register_callback(void* callback, int callback_id);
void unregister_callback(void* callback);
bool register_call_result(void* callback, SteamApiCall call);
void unregister_call_result(void* callback, SteamApiCall call);

} // namespace gsscoop::platform::steam
