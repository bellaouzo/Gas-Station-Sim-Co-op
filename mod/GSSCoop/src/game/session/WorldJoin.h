#pragma once
// Client: before joining, downloads the host's save, loads it through the main menu's Continue, and then
// hands the host back to CoopController to join as usual. Game thread only.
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
        std::uint64_t steam_id{};  // 0 = ENet to address
        std::string address;
        std::string room;  // sent in Hello
    };

    WorldJoin(NetStack& net, ClientSaves& saves, MainMenuButtons& menu, SessionUi& ui)
        : m_net(net), m_saves(saves), m_menu(menu), m_ui(ui)
    {
    }

    void begin(Host host, core::SessionConfig config, std::string_view map, double now);
    // map is the current world's short name; context is any object in it, for opening the menu
    void tick(double now, std::string_view map, bool in_world, RC::Unreal::UObject* context);
    // true if the host's world had started loading, so it is what the player is in now
    bool cancel(std::string_view reason);
    // Before the engine loads any map; map is its short name, empty if unknown. Once the host's save is
    // written, any map but the menu is taken to be the host's world, even when the player clicked Continue.
    void on_load_map(std::string_view map);

    bool busy() const { return m_stage != Stage::Idle; }
    // true while the menu's buttons should be left alone
    bool using_menu() const { return m_stage == Stage::Continue || m_stage == Stage::Loading; }
    struct Progress
    {
        core::UiState::JoinStage stage{core::UiState::JoinStage::Connecting};
        std::optional<float> fraction;
        std::uint32_t received{}, total{};  // bytes
    };
    Progress progress() const;
    // the host's world is loaded: join it now
    std::optional<Host> take_ready();

  private:
    enum class Stage
    {
        Idle,
        Fetching,
        ToMenu,
        Continue,
        Loading,
        Ready,
    };

    void tick_fetch(double now, bool on_menu);
    void tick_continue(double now);
    void tick_to_menu(double now, RC::Unreal::UObject* context);
    void fail(std::string_view why, double now);
    void reset();
    void close_fetch();

    NetStack& m_net;
    ClientSaves& m_saves;
    MainMenuButtons& m_menu;
    SessionUi& m_ui;
    Stage m_stage{Stage::Idle};
    Host m_host;
    std::unique_ptr<core::Session> m_session;
    core::Transport* m_transport{};
    core::Bytes m_data;
    std::string m_file;
    double m_deadline{};
    double m_continue_at{};
    std::uint32_t m_received{};
    bool m_menu_requested{};
    bool m_written{};
    bool m_load_started{};  // the host's world is loading, so the written saves are in use
};

} // namespace gsscoop::game
