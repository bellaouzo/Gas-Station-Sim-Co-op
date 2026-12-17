// UE4SS entry point, the mod itself lives in game/CoopController
#include "common/Platform.h"
#include "core/Faults.h"
#include "core/Version.h"
#include "game/CoopController.h"
#include "game/engine/Log.h"
#include "game/ui/CoopPanel.h"
#include "game/ui/HostToolsPanel.h"
#include "game/ui/UiBridge.h"
#include "platform/Config.h"

#include <exception>
#include <filesystem>
#include <memory>
#include <Mod/CppUserModBase.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <UE4SSProgram.hpp>
#include <Unreal/AActor.hpp>
#include <Unreal/Hooks/Hooks.hpp>
#include <utility>

namespace
{

using namespace gsscoop;

class GSSCoopMod final : public RC::CppUserModBase
{
  public:
    GSSCoopMod()
    {
        ModName = STR("GSSCoop");
        const std::string version = core::k_mod_version;
        ModVersion = RC::StringType(version.begin(), version.end());
        ModDescription = STR("Co-op for Gas Station Simulator: see other players in your station.");
        ModAuthors = STR("GSSCoop contributors");

        const auto mod_dir = std::filesystem::path(RC::UE4SSProgram::get_program().get_mods_directory()) / "GSSCoop";
        game::open_log_file(mod_dir / "logs");
        const auto config_path = mod_dir / "config" / "GSSCoop.ini";
        auto config = platform::load_or_create_config(config_path);
        const bool host_tools = config.host_tools;
        m_keys_line = platform::key_summary(config.keys);
        m_controller = std::make_unique<game::CoopController>(std::move(config), m_bridge);
        register_tab(STR("Co-op"), &GSSCoopMod::render_coop_tab);
        if (host_tools)
        {
            m_tools_panel.emplace(m_tools_bridge, mod_dir / "config" / "HostToolsPins.txt");
            m_controller->attach_host_tools(m_tools_bridge);
            register_tab(STR("Host tools"), &GSSCoopMod::render_tools_tab);
        }
    }

    ~GSSCoopMod() override
    {
        for (const auto id : {m_tick_id, m_post_tick_id, m_load_map_id, m_end_play_id})
        {
            if (id != RC::Unreal::Hook::ERROR_ID)
            {
                RC::Unreal::Hook::UnregisterCallback(id);
            }
        }
        m_controller.reset(); // stops the network thread
        game::flush_log();
    }

    auto on_unreal_init() -> void override
    {
        m_tick_id = RC::Unreal::Hook::RegisterEngineTickPreCallback(
            [this](auto&, RC::Unreal::UEngine*, float, bool) {
                guarded("tick", m_tick_threw, [this] { m_controller->tick(); });
            },
            {false, false, STR("GSSCoop"), STR("GameThreadTick")});
        m_post_tick_id = RC::Unreal::Hook::RegisterEngineTickPostCallback(
            [this](auto&, RC::Unreal::UEngine*, float, bool) {
                guarded("after tick", m_post_tick_threw, [this] { m_controller->after_tick(); });
            },
            {false, false, STR("GSSCoop"), STR("GameThreadAfterTick")});
        m_load_map_id = RC::Unreal::Hook::RegisterLoadMapPreCallback(
            [this](auto&, RC::Unreal::UEngine*, auto&, auto url, auto*, auto&) {
                guarded("map load", m_load_map_threw,
                        [&] { m_controller->on_load_map(std::wstring_view(*url.Map, url.Map.Len())); });
            },
            {false, false, STR("GSSCoop"), STR("LoadMap")});
        // UE4SS skips mod cleanup when the process exits, so catch the engine ending every actor's play
        // with Quit on its way out (game thread).
        m_end_play_id = RC::Unreal::Hook::RegisterEndPlayPreCallback(
            [this](auto&, RC::Unreal::AActor*, RC::Unreal::EEndPlayReason reason) {
                if (reason == RC::Unreal::EEndPlayReason::Quit)
                {
                    guarded("game quit", m_quit_threw, [this] { m_controller->on_game_quit(); });
                }
            },
            {false, false, STR("GSSCoop"), STR("GameQuit")});
        game::log_info("mod", std::string("GSSCoop ") + core::k_mod_version + " loaded; keys: " + m_keys_line);
    }

  private:
    // An exception must not unwind into the engine. The game keeps running, and a failure that repeats is
    // logged again every half minute with its count.
    template <class Fn> static void guarded(const char* what, core::FaultCounter& faults, Fn&& fn) noexcept
    {
        try
        {
            fn();
        }
        catch (...)
        {
            try
            {
                if (const auto report = faults.failed(platform::now_seconds()); report.log)
                {
                    game::log_error("mod",
                                    std::string(what) + " failed: " + core::fault_text(core::current_error(), report));
                }
            }
            catch (...)
            {
            }
        }
    }

    // GUI thread
    static void render_coop_tab(RC::CppUserModBase* mod)
    {
        UE4SS_ENABLE_IMGUI()
        auto* self = static_cast<GSSCoopMod*>(mod);
        try
        {
            self->m_panel.render();
        }
        catch (const std::exception& e)
        {
            if (!std::exchange(self->m_panel_threw, true))
            {
                game::log_error("ui", std::string("co-op tab failed: ") + e.what());
            }
        }
    }

    static void render_tools_tab(RC::CppUserModBase* mod)
    {
        UE4SS_ENABLE_IMGUI()
        auto* self = static_cast<GSSCoopMod*>(mod);
        try
        {
            if (self->m_tools_panel)
            {
                self->m_tools_panel->render();
            }
        }
        catch (const std::exception& e)
        {
            if (!std::exchange(self->m_tools_threw, true))
            {
                game::log_error("ui", std::string("host tools tab failed: ") + e.what());
            }
        }
    }

    // Declared before the controller and the panels so they outlive them.
    game::UiBridge m_bridge;
    game::CoopPanel m_panel{m_bridge};
    game::HostToolsBridge m_tools_bridge;
    std::optional<game::HostToolsPanel> m_tools_panel;
    std::string m_keys_line;
    bool m_panel_threw{};
    bool m_tools_threw{};
    core::FaultCounter m_tick_threw;
    core::FaultCounter m_post_tick_threw;
    core::FaultCounter m_load_map_threw;
    core::FaultCounter m_quit_threw;
    std::unique_ptr<game::CoopController> m_controller;
    RC::Unreal::Hook::GlobalCallbackId m_tick_id{RC::Unreal::Hook::ERROR_ID};
    RC::Unreal::Hook::GlobalCallbackId m_post_tick_id{RC::Unreal::Hook::ERROR_ID};
    RC::Unreal::Hook::GlobalCallbackId m_load_map_id{RC::Unreal::Hook::ERROR_ID};
    RC::Unreal::Hook::GlobalCallbackId m_end_play_id{RC::Unreal::Hook::ERROR_ID};
};

} // namespace

#define GSSCOOP_API __declspec(dllexport)
extern "C"
{
    GSSCOOP_API RC::CppUserModBase* start_mod()
    {
        return new GSSCoopMod();
    }

    GSSCOOP_API void uninstall_mod(RC::CppUserModBase* mod)
    {
        delete mod;
    }
}
