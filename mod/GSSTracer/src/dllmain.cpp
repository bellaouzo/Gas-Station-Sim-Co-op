// Research mod that logs which game functions run while you do something.
#include "BytecodeDump.h"
#include "common/Platform.h"
#include "Tracer.h"
#include "TracerConfig.h"
#include "TracerLog.h"
#include "TraceText.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <Mod/CppUserModBase.hpp>
#include <process.h>
#include <UE4SSProgram.hpp>
#include <Unreal/Hooks/Hooks.hpp>
#include <utility>

namespace
{

using namespace gsstracer;

class GSSTracerMod final : public RC::CppUserModBase
{
  public:
    GSSTracerMod()
    {
        ModName = STR("GSSTracer");
        ModVersion = STR("0.7.0-beta");
        ModDescription = STR("Research: logs Blueprint/native game function calls to a trace file.");
        ModAuthors = STR("GSSCoop contributors");

        const auto mods = std::filesystem::path(RC::UE4SSProgram::get_program().get_mods_directory());
        const auto dir = mods / "GSSTracer";
        m_dir = dir;
        m_probe_done = mods / "CoopProbe" / "dumps-done.txt";
        TraceRun run;
        run.tracer_version = narrow(ModVersion);
        run.game_build = read_game_build(mods);
        run.role = clean_role(gsscoop::platform::env_var("GSSCOOP_ROLE"));
        run.pid = static_cast<std::uint32_t>(_getpid());
        m_tracer = std::make_unique<Tracer>(dir / "traces", dir / "config" / "GSSTracer.ini", std::move(run));

        // These run on the keybind thread, so they only set request flags.
        register_keydown_event(RC::Input::Key::F2, [this] {
            if (gsscoop::platform::own_window_has_focus())
                m_tracer->request_toggle();
        });
        register_keydown_event(RC::Input::Key::F3, [this] {
            if (gsscoop::platform::own_window_has_focus())
                m_tracer->request_baseline();
        });
        register_keydown_event(RC::Input::Key::F4, [this] {
            if (gsscoop::platform::own_window_has_focus())
                m_tracer->request_clear();
        });
        register_keydown_event(RC::Input::Key::INS, [this] {
            if (gsscoop::platform::own_window_has_focus())
                m_bytecode_requested = true;
        });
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
            [this](auto&, RC::Unreal::UEngine*, float, bool) {
                const double now = gsscoop::platform::now_seconds();
                m_tracer->tick(now);
                poll_bytecode(now);
            },
            {false, false, STR("GSSTracer"), STR("GameThreadTick")});
        log_info("loaded: F3 baseline (stand still), F2 start/stop recording, F4 clear mutes, Insert dump bytecode");
    }

  private:
    // dump-game.ps1 arms bytecode-armed.txt; the dump then waits for CoopProbe's dumps to finish, so it sees
    // every class the full asset load brought in.
    void poll_bytecode(double now)
    {
        if (!m_bytecode_requested && now >= m_next_flag_check)
        {
            m_next_flag_check = now + 2.0;
            std::error_code ec;
            if (std::filesystem::exists(m_dir / "bytecode-armed.txt", ec) && std::filesystem::exists(m_probe_done, ec))
            {
                std::filesystem::remove(m_dir / "bytecode-armed.txt", ec);
                m_bytecode_requested = true;
            }
        }
        if (!m_bytecode_requested.exchange(false))
        {
            return;
        }
        std::error_code ec;
        std::filesystem::remove_all(m_dir / "bytecode", ec);
        const int count = gsstracer::dump_blueprint_bytecode(m_dir / "bytecode");
        std::ofstream(m_dir / "bytecode-done.txt") << count << " classes\n";
    }

    std::unique_ptr<Tracer> m_tracer;
    std::filesystem::path m_dir;
    std::filesystem::path m_probe_done;
    std::atomic<bool> m_bytecode_requested{false};
    double m_next_flag_check{0.0};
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
