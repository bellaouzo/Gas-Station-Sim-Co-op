#pragma once
// runs one co-op session from the game thread tick
#include "core/Every.h"
#include "core/Faults.h"
#include "core/protocol/ActionMessages.h"
#include "core/protocol/SessionMessages.h"
#include "core/session/Actions.h"
#include "core/session/PoseStream.h"
#include "core/session/RejoinRetry.h"
#include "core/session/RejoinTicket.h"
#include "core/session/Session.h"
#include "core/sync/Authority.h"
#include "core/update/UpdateStatus.h"
#include "core/Version.h"
#include "game/engine/HookRegistry.h"
#include "game/players/LocalPlayer.h"
#include "game/session/ClientSaves.h"
#include "game/session/CoopWorlds.h"
#include "game/session/IntroWatch.h"
#include "game/session/NetStack.h"
#include "game/session/SaveShare.h"
#include "game/session/WorldJoin.h"
#include "game/tools/HostTools.h"
#include "game/ui/CoopKeys.h"
#include "game/ui/MainMenuButtons.h"
#include "game/ui/PauseGuard.h"
#include "game/ui/SessionUi.h"
#include "game/ui/UiBridge.h"
#include "platform/Config.h"
#include "platform/update/Updater.h"
#include "SyncSystems.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gsscoop::game
{

class CoopController
{
  public:
    // bridge must outlive the controller; the ImGui panel shares it
    CoopController(platform::Config config, UiBridge& bridge);
    ~CoopController();

    // Turns on the Host tools tab's game side. bridge must outlive the controller.
    void attach_host_tools(HostToolsBridge& bridge);

    // game thread only
    void tick();
    // After the engine's own tick: sends what the game's calls queued during it, instead of next frame.
    void after_tick();
    // Before the engine loads any map (menu, load game, reload). The old world is about to go.
    // map is the URL's map, a short name or a package path.
    void on_load_map(std::wstring_view map);
    // The game is closing. Says goodbye to peers and leaves the dying world alone.
    void on_game_quit();

    // hooks stay attached with or without a session
    HookRegistry& hooks() { return m_hooks; }
    EntityRegistry& entities() { return m_sync.entities(); }
    // Host: register what a client may ask for. Client: ask; `done` always runs (TimedOut without a session).
    core::ActionHost& action_host() { return m_sync.action_host(); }
    void request_action(core::ActionId action, core::NetId entity, core::Bytes args, core::ActionDone done);

  private:
    // the co-op keys: presses become requests, and the overlay follows the PlayerList key
    void handle_keys(double now);
    void handle_requests(double now);
    void handle_commands(double now);
    void handle_lobby(double now);
    // by_code: host with a room code (RoomCode, or a new random one) that finds this game through Steam
    void start(core::Role role, double now, bool by_code = false);
    // looks the code up over Steam and joins that game; without Steam, joins HostAddress with the code
    void join_by_code(const std::string& code, double now);
    // host_steam_id 0 joins HostAddress over ENet, unless HostAddress is steam:<id>. With LoadHostStation
    // the host's save is loaded first (WorldJoin), then join_host runs. lobby_room is the room code a Steam
    // lobby carried; without one the configured RoomCode is sent.
    void start_client(std::uint64_t host_steam_id, double now, std::optional<std::string> lobby_room = std::nullopt);
    // the rest of start_client, once the host is known
    void start_join(const WorldJoin::Host& target, double now);
    void join_host(const WorldJoin::Host& host, double now);
    // Without LoadHostStation a join from the menu loads the player's own latest save first, so it needs
    // one. Warns when there is none.
    bool has_save_to_join(double now);
    void tick_world_join(double now);
    void handle_join_click(double now);
    // GSSCOOP_AUTO=host, join or join:<address>, for scripted tests: hosts or joins from the main menu
    // once. The address replaces HostAddress for this run only.
    void read_auto_start();
    void handle_auto_start(double now);
    bool begin_session(core::Role role, core::Transport* transport, const std::string& error, const std::string& room,
                       double now);
    // why is what the other players are told. keep_rejoin: a client keeps its rejoin ticket.
    void stop(std::string_view reason, core::LeaveReason why = core::LeaveReason::Stopped, bool keep_rejoin = false);
    // A client's session ended without the player asking (the host left, refused or stopped answering).
    // Unless it never reached the host's world, it goes back to the main menu.
    void leave_host(const std::string& reason, bool joined, double now, bool keep_rejoin = false);
    // CoopRejoin.cpp: getting back into the host's game after a lost connection, or after a crash
    void on_welcomed(const core::ev::Welcomed& e, double now);
    void on_session_ended(const core::ev::Ended& e, double now);
    std::uint64_t saved_rejoin_token();
    void write_ticket();
    void forget_rejoin();
    void stop_rejoining(std::string_view why, double now);
    void tick_rejoin(double now);
    void rejoin_attempt(double now);
    WorldJoin::Host rejoin_target() const;
    // The player left (Co-op tab or key). A client goes back to the main menu like in leave_host.
    void leave(std::string_view reason, double now);
    void return_to_menu(bool joined, double now);
    // CoopUi.cpp: the overlay, the menu line and the Co-op tab's snapshot
    void update_ui(double now);
    void publish_panel(double now);
    void handle_menu(double now);
    // CoopWorldHost.cpp: the co-op worlds screen's choices, and loading a world to host it
    void handle_world_choice(const MainMenuButtons::Choice& choice, double now);
    void tick_worlds(double now);
    // A map was picked for a new game after New world; false if the world could not be made.
    bool start_new_world();
    // Everyone in the session, or just this player without one.
    std::vector<std::string> player_names() const;
    // queues the lobby of a Steam friend who is hosting; false if none is
    bool find_hosting_friend(double now);
    // a save is loaded and the player exists: not the main menu and not mid-load
    bool in_game_world(double now);
    // the player exists but the game hasn't finished applying the save
    bool save_still_loading(double now);
    // the configured name, or the Steam name if it was left at the default
    std::string shown_name() const;
    void pump_network(double now);
    void apply(const core::SessionEvent& event, double now);
    // CoopServe.cpp. Host: saves first, then sends the save to everyone waiting once it is on disk. While
    // its own new-game intro runs, the requests wait and the clients are told why.
    void serve_world(core::PeerId peer, const std::string& name, double now);
    void serve_waiting_worlds(double now);
    void hold_waiting_worlds(double now);
    void tick_intro(double now);
    void send_local_pose(double now);
    // CoopTools.cpp: the Host tools and their test save restore
    void tick_host_tools(double now);
    void start_restore(const std::string& folder, double now);
    void tick_restore(double now);
    void end_restore(const std::string& text, double now, bool error);
    void restore_at_quit();
    // After the copy: reads the save list again and picks the slot to load, or closes the game.
    void after_restore_copy(double now);
    void check_join_deadline(double now);
    std::string host_address() const;
    // CoopDebug.cpp
    void apply_log_setting();
    // Writes the session, network counters, hooks, entities and every system's state to the log.
    void dump_state(double now);
    void warn_send_failures(double now);
    void fill_net_stats(UiSnapshot& snap) const;
    // CoopUpdate.cpp: the updater behind the main menu's update button and the Co-op tab
    void start_updater();
    void tick_updater(double now);
    void install_update();
    // The menu line, or the update's news while the menu has nothing else to say.
    core::UiState::MenuLine with_update_line(core::UiState::MenuLine line) const;
    void fill_update(UiSnapshot& snap) const;
    static std::string refusal_text(const core::ev::Rejected& e);
    void note_version_reject(core::RejectReason reason, double now);
    void on_version_refused(const core::ev::VersionRefused& e, double now);

    platform::Config m_config;
    core::SuppressMode m_suppress_mode{core::SuppressMode::Off};
    SyncSystems m_sync{m_config}; // before m_hooks, like the next four: hook callbacks must outlive the hooks
    PauseGuard m_pause;
    SessionUi m_ui; // for the overlay's draw hook
    CoopKeys m_keys{m_config.path, m_config.keys};
    MainMenuButtons m_menu{m_keys, m_config};
    SaveShare m_save_share; // host
    IntroWatch m_intro;
    HookRegistry m_hooks;
    NetStack m_net; // before m_session, which holds a reference to its transport
    core::Transport* m_transport{};
    std::unique_ptr<core::Session> m_session;
    LocalPlayer m_local;
    ClientSaves m_client_saves;
    CoopWorlds m_worlds{m_client_saves}; // host's co-op worlds; after m_client_saves, whose guard it uses
    std::string m_session_map;
    std::string m_join_label;                     // shown while joining: the host's name or address
    std::string m_join_name;                      // the friend picked to join, until the join starts
    std::optional<std::uint64_t> m_pending_lobby; // an invite waiting for Steam (or, without LoadHostStation, a world)
    struct LobbyWait
    {
        std::string target; // "room <code>" or "<friend>'s game", for the menu
        double since{};
    };
    std::optional<LobbyWait> m_lobby_wait;                           // a Steam code search or lobby join is running
    std::vector<std::pair<core::PeerId, std::string>> m_world_waits; // host: joiners waiting for the save
    WorldJoin m_world_join{m_net, m_client_saves, m_menu, m_ui, m_intro};
    core::Every m_hold_notice{5.0}; // host: tells the waiting clients the intro still runs; they give up after 15 s
    bool m_save_after_intro{};      // host: requests were held for the intro, so save once it ends
    bool m_save_retried{};          // host: the save for the waiting clients was tried a second time
    bool m_pending_host{};          // Host co-op pressed in the menu; hosts once the save is loaded
    bool m_pending_host_code{};     // ... with a room code
    bool m_host_new_game{};         // New game pressed for hosting; hosts if a map is picked before the next map load
    bool m_new_world{};             // ... and the new game becomes a new co-op world
    std::string m_host_code;        // the room code this host was found by, while hosting by code
    bool m_pending_join{};          // Join co-op pressed in the menu without an invite (ENet)
    bool m_invite_when_hosting{};
    enum class AutoStart
    {
        Off,
        Host,
        Join,
    };
    AutoStart m_auto{AutoStart::Off}; // set from GSSCOOP_AUTO, back to Off once it ran
    bool m_auto_hosting{};            // the pending host came from GSSCOOP_AUTO: no Steam invite overlay
    double m_invite_continue_at{};    // when Continue ran for a pending invite; 0 = not yet
    core::Every m_send{core::k_send_interval};
    core::PoseStream m_pose_stream;
    double m_join_deadline{}; // client only, until the host welcomes us
    std::string m_end_notice; // why the host ended our session, shown as the status for a while
    double m_end_notice_until{};
    bool m_quitting{};
    bool m_left_host_world{};              // a client left, but the host's world is still loaded: F9 stays blocked
    std::optional<double> m_loading_since; // the player appeared while the save was still loading
    bool m_load_wait_warned{};
    bool m_load_flag_warned{};
    std::unique_ptr<HostTools> m_tools;
    core::FaultCounter m_event_faults;
    struct Restore
    {
        enum class Stage
        {
            ToMenu,
            Copy,
            Continue,
            Quit, // the copy is in place but the game's save list is stale: close so a restart reads it
        };
        Stage stage{Stage::ToMenu};
        std::string folder; // the SaveGames_backup_* folder being put back
        double since{};     // when the stage began
        std::string slot;   // the save Continue is expected to load
    };
    std::optional<Restore> m_restore;
    std::string m_restore_at_quit; // a backup to copy over the saves when the game closes
    std::atomic<bool> m_host_requested{false};
    std::atomic<bool> m_join_requested{false};
    std::atomic<bool> m_dump_requested{false};
    std::uint64_t m_failures_warned{};
    core::Every m_failure_warn{10.0};
    WorldJoin::Host m_join_target; // where the last join went
    core::RejoinTicket m_ticket;   // client: from the host's Welcome, kept while joined or rejoining
    core::RejoinRetry m_rejoin;
    std::uint64_t m_sent_token{}; // the rejoin token in this session's Hello
    core::Every m_ticket_write{120.0};
    std::unique_ptr<platform::Updater> m_updater;
    core::UpdateStatus m_update; // the updater's status as of this tick
    std::string m_version_line;  // for the player list's footer, from m_update
    std::uint64_t m_update_revision{};
    bool m_update_announced{};
};

} // namespace gsscoop::game
