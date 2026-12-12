#pragma once
// Client: before joining, downloads the host's save, loads it the way F9 does (or through the main menu's
// Continue when that fails), and then hands the host back to CoopController to join as usual. A new-game
// intro is never cut off: the client waits for its own, and watches one too when the host is in its intro.
// Game thread only.
#include "core/protocol/WorldMessages.h"
#include "core/session/Session.h"
#include "core/UiState.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class ClientSaves;
class IntroWatch;
class MainMenuButtons;
class NetStack;
class SessionUi;

// GameplayStatics:OpenLevel to the main menu map; the load happens on a later frame
bool open_main_menu(RC::Unreal::UObject* context);

class WorldJoin
{
  public:
    struct Host
    {
        std::uint64_t steam_id{}; // 0 = ENet to address
        std::string address;
        std::string room; // sent in Hello
    };

    WorldJoin(NetStack& net, ClientSaves& saves, MainMenuButtons& menu, SessionUi& ui, const IntroWatch& intro)
        : m_net(net), m_saves(saves), m_menu(menu), m_ui(ui), m_intro(intro)
    {
    }

    void begin(Host host, core::SessionConfig config, std::string_view map, double now);
    // map is the current world's short name; context is any object in it, for opening a level
    void tick(double now, std::string_view map, bool in_world, RC::Unreal::UObject* context);
    // true if the host's world had started loading, so it is what the player is in now
    bool cancel(std::string_view reason);
    // Before the engine loads any map; map is its short name, empty if unknown. Once the host's save is
    // written, any map but the menu is taken to be the host's world, even when the player clicked Continue.
    void on_load_map(std::string_view map);

    bool busy() const { return m_stage != Stage::Idle; }
    struct Progress
    {
        core::UiState::JoinStage stage{core::UiState::JoinStage::Connecting};
        std::optional<float> fraction;
        std::uint32_t received{}, total{}; // bytes
        int wait_seconds{};
    };
    Progress progress(double now) const;
    // the host's world is loaded: join it now
    std::optional<Host> take_ready();

  private:
    enum class Stage
    {
        Idle,
        OwnIntro, // this player's own new-game intro plays; the fetch starts after it
        Fetching,
        DirectLoad, // the host's save is written as a slot and loaded like F9 does
        ToMenu,     // fallback: to the main menu for its Continue
        Continue,
        Loading,
        Ready,
    };

    void start_fetch(double now, std::string_view map);
    void tick_fetch(double now, std::string_view map);
    void on_wait(const core::ev::WorldWait& wait, double now, bool on_menu);
    void tick_own_intro(double now, std::string_view map, bool in_world);
    void tick_direct(double now, std::string_view map, RC::Unreal::UObject* context);
    void tick_continue(double now);
    void tick_to_menu(double now, std::string_view map, RC::Unreal::UObject* context);
    void tick_loading(double now, std::string_view map, bool in_world);
    // The direct load did not start: try the menu's Continue if this player has a save, else give up.
    void fall_back(std::string_view why, double now, std::string_view map);
    void fail(std::string_view why, double now);
    void reset();
    void close_fetch();

    NetStack& m_net;
    ClientSaves& m_saves;
    MainMenuButtons& m_menu;
    SessionUi& m_ui;
    const IntroWatch& m_intro;
    Stage m_stage{Stage::Idle};
    Host m_host;
    core::SessionConfig m_config;
    std::unique_ptr<core::Session> m_session;
    core::Transport* m_transport{};
    core::Bytes m_data;
    std::string m_file;
    std::string m_level; // the host's map, opened by the direct load
    std::string m_slot;  // the slot the host's save was written as
    double m_deadline{};
    double m_continue_at{};
    std::uint32_t m_received{};
    std::optional<core::ev::WorldWait> m_wait; // the host's last wait notice
    double m_wait_since{};
    double m_wait_until{};     // the notice's estimate of when the save comes
    bool m_new_game_started{}; // this join started the player's own new game
    bool m_load_called{};      // InitLoadGame ran
    bool m_opened{};           // OpenLevel ran
    bool m_fell_back{};        // the direct load failed once; Continue is the last try
    bool m_menu_requested{};
    bool m_written{};
    bool m_load_started{}; // the host's world is loading, so the written saves are in use
};

} // namespace gsscoop::game
