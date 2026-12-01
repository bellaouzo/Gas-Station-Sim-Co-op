// GSSTracer: research mod that records which game functions run when you do something.
// Entry point only: metadata, keybinds, game-thread tick. Logic lives in Tracer.
#include "Tracer.h"
#include "TracerConfig.h"
#include "TracerLog.h"
#include "common/Platform.h"

#include <Mod/CppUserModBase.hpp>
#include <UE4SSProgram.hpp>
#include <Unreal/Hooks/Hooks.hpp>

#include <filesystem>
#include <memory>

namespace
{

using namespace gsstracer;

class GSSTracerMod final : public RC::CppUserModBase
{
  public:
    GSSTracerMod()
    {
        ModName = STR("GSSTracer");
        ModVersion = STR("0.1.0");
        ModDescription = STR("Research: logs Blueprint/native game function calls to a trace file.");
        ModAuthors = STR("GSSCoop contributors");

        const auto dir = std::filesystem::path(RC::UE4SSProgram::get_program().get_mods_directory()) / "GSSTracer";
        m_tracer = std::make_unique<Tracer>(dir / "traces", load_or_create_tracer_config(dir / "config" / "GSSTracer.ini"));

        // Keybind thread: only set request flags, and only for the focused game window.
        register_keydown_event(RC::Input::Key::F2, [this] { if (gsscoop::platform::own_window_has_focus()) m_tracer->request_toggle(); });
        register_keydown_event(RC::Input::Key::F3, [this] { if (gsscoop::platform::own_window_has_focus()) m_tracer->request_baseline(); });
        register_keydown_event(RC::Input::Key::F4, [this] { if (gsscoop::platform::own_window_has_focus()) m_tracer->request_clear(); });
    }

    ~GSSTracerMod() override
    {
        if (m_tick_id != RC::Unreal::Hook::ERROR_ID)
        {
            RC::Unreal::Hook::UnregisterCallback(m_tick_id);
        }
        m_tracer.reset();
    }

    auto on_unreal_init() -> void override
    {
        m_tick_id = RC::Unreal::Hook::RegisterEngineTickPreCallback(
            [this](auto&, RC::Unreal::UEngine*, float, bool) { m_tracer->tick(gsscoop::platform::now_seconds()); },
            {false, false, STR("GSSTracer"), STR("GameThreadTick")});
        log_info("loaded: F3 baseline (stand still), F2 start/stop recording, F4 clear mutes");
    }

  private:
    std::unique_ptr<Tracer> m_tracer;
    RC::Unreal::Hook::GlobalCallbackId m_tick_id{RC::Unreal::Hook::ERROR_ID};
};

} // namespace

#define GSSTRACER_API __declspec(dllexport)
extern "C"
{
    GSSTRACER_API RC::CppUserModBase* start_mod()
    {
        return new GSSTracerMod();
    }

    GSSTRACER_API void uninstall_mod(RC::CppUserModBase* mod)
    {
        delete mod;
    }
}
