#pragma once
// Flat API entry points, filled by steam::init(). Only SteamApi.cpp and SteamNetworking.cpp use this.
#include "SteamTypes.h"

#include <cstdint>

namespace gsscoop::platform::steam
{

struct Interfaces
{
    void* user{};
    void* friends{};
    void* apps{};
    void* matchmaking{};
    void* sockets{};
    void* utils{};
};

struct Fns
{
    HSteamUser (*get_hsteam_user)(){};
    void (*register_callback)(void* callback, int callback_id){};
    void (*unregister_callback)(void* callback){};
    void (*register_call_result)(void* callback, SteamApiCall call){};
    void (*unregister_call_result)(void* callback, SteamApiCall call){};

    std::uint64_t (*user_steam_id)(void* self){};
    const char* (*persona_name)(void* self){};
    bool (*set_rich_presence)(void* self, const char* key, const char* value){};
    void (*clear_rich_presence)(void* self){};
    void (*activate_overlay)(void* self, const char* dialog){};
    void (*activate_invite_dialog)(void* self, std::uint64_t lobby_id){};
    int (*friend_count)(void* self, int flags){};
    std::uint64_t (*friend_by_index)(void* self, int index, int flags){};
    bool (*friend_game_played)(void* self, std::uint64_t friend_id, FriendGameInfo* out){};
    const char* (*friend_name)(void* self, std::uint64_t friend_id){};
    int (*app_build_id)(void* self){};
    int (*dlc_count)(void* self){};
    bool (*dlc_by_index)(void* self, int index, AppId* app, bool* available, char* name, int name_size){};
    bool (*dlc_installed)(void* self, AppId app){};

    SteamApiCall (*create_lobby)(void* self, int lobby_type, int max_members){};
    SteamApiCall (*join_lobby)(void* self, std::uint64_t lobby_id){};
    void (*leave_lobby)(void* self, std::uint64_t lobby_id){};
    bool (*set_lobby_data)(void* self, std::uint64_t lobby_id, const char* key, const char* value){};
    const char* (*lobby_data)(void* self, std::uint64_t lobby_id, const char* key){};
    std::uint64_t (*lobby_owner)(void* self, std::uint64_t lobby_id){};
    void (*add_list_string_filter)(void* self, const char* key, const char* value, int comparison){};
    void (*add_list_distance_filter)(void* self, int distance){};
    void (*add_list_count_filter)(void* self, int max_results){};
    SteamApiCall (*request_lobby_list)(void* self){};
    std::uint64_t (*lobby_by_index)(void* self, int index){};

    void (*init_relay_network_access)(void* self){};
    void (*identity_set_steam_id)(NetworkingIdentity* self, std::uint64_t steam_id){};
    void (*release_message)(NetworkingMessage* message){};

    HSteamListenSocket (*listen_p2p)(void* self, int virtual_port, int option_count, const ConfigValue* options){};
    HSteamNetConnection (*connect_p2p)(void* self, const NetworkingIdentity* identity, int virtual_port,
                                       int option_count, const ConfigValue* options){};
    int (*accept)(void* self, HSteamNetConnection conn){};
    bool (*close)(void* self, HSteamNetConnection conn, int reason, const char* debug, bool linger){};
    bool (*close_listen_socket)(void* self, HSteamListenSocket socket){};
    int (*send)(void* self, HSteamNetConnection conn, const void* data, std::uint32_t size, int flags,
                std::int64_t* message_number){};
    int (*flush)(void* self, HSteamNetConnection conn){};
    int (*receive_on_connection)(void* self, HSteamNetConnection conn, NetworkingMessage** out, int max){};
    HSteamNetPollGroup (*create_poll_group)(void* self){};
    bool (*destroy_poll_group)(void* self, HSteamNetPollGroup group){};
    bool (*set_poll_group)(void* self, HSteamNetConnection conn, HSteamNetPollGroup group){};
    int (*receive_on_poll_group)(void* self, HSteamNetPollGroup group, NetworkingMessage** out, int max){};
    int (*real_time_status)(void* self, HSteamNetConnection conn, ConnectionRealTimeStatus* status, int lanes,
                            void* lane_status){};
    void (*run_socket_callbacks)(void* self){};
};

// both are empty until init() succeeds; check available() first
const Fns& fns();
const Interfaces& interfaces();

} // namespace gsscoop::platform::steam
