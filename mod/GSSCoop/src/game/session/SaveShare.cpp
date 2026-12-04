#include "SaveShare.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "core/protocol/WorldMessages.h"
#include "platform/SaveGuard.h"
#include "platform/WorldSave.h"

#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <chrono>
#include <cstdint>
#include <format>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_init_load_game = "/Script/GSS2.GSSGameInstance:InitLoadGame";
constexpr double k_save_wait = 5.0;  // the client allows 10 s past its connect timeout for the answer
constexpr double k_save_poll = 0.2;
// File times come from a clock that only ticks every 15 ms or so, so a file written right after now()
// can look older than it.
constexpr auto k_clock_slack = std::chrono::seconds(2);

struct RawString
{
    const wchar_t* data;
    std::int32_t num;  // characters, with the terminator
    std::int32_t max;
};

} // namespace

void SaveShare::install(HookRegistry& hooks)
{
    hooks.pre(k_init_load_game, "saves", [this](HookCall& call) {
        const auto* slot = call.param<RawString>("USaveGame");
        if (!slot || !slot->data || slot->num <= 1)
        {
            return;
        }
        m_loaded_slot = narrow(std::wstring_view(slot->data, static_cast<std::size_t>(slot->num - 1)));
        log_info("saves", "the game is loading save slot " + m_loaded_slot);
    });
}

void SaveShare::on_load_map()
{
    m_loaded_at = std::filesystem::file_time_type::clock::now();
}

std::optional<SaveShare::Save> SaveShare::load(std::string& error) const
{
    const auto dir = platform::default_save_dir();
    const auto path = dir.empty() ? std::nullopt : platform::pick_host_save(dir, m_loaded_at, m_loaded_slot);
    if (!path)
    {
        error = "no save file found";
        return std::nullopt;
    }
    auto data = platform::read_save(*path, core::k_max_world_size);
    if (data.empty())
    {
        error = "could not read " + path->filename().string();
        return std::nullopt;
    }
    const std::string file = path->filename().string();
    log_info("saves", std::format("sharing {} ({} bytes; loaded slot '{}')", file, data.size(), m_loaded_slot));
    return Save{std::make_shared<const core::Bytes>(std::move(data)), file};
}

bool SaveShare::save_now(RC::Unreal::UObject* context, double now)
{
    if (m_save_deadline && now <= *m_save_deadline)
    {
        return true;  // one save serves everyone who asked meanwhile
    }
    auto* library = RC::Unreal::UObjectGlobals::StaticFindObject<RC::Unreal::UObject*>(
        nullptr, nullptr, STR("/Script/GSS2.Default__GameManagerLibrary"));
    if (!library || !context)
    {
        log_warn("saves", "can't save before sending the world (GameManagerLibrary not found); sending the last save");
        return false;
    }
    // F5 calls this with the player and no quest; the save is written before it returns.
    FunctionCall save(library, STR("AutoSave"));
    save.set("WorldContextObject", context);
    save.set("ForceSave", false);
    m_save_started = std::filesystem::file_time_type::clock::now() - k_clock_slack;
    if (!save.invoke())
    {
        log_warn("saves", "could not call GameManagerLibrary:AutoSave; sending the last save");
        return false;
    }
    m_save_deadline = now + k_save_wait;
    m_next_check = now;
    return true;
}

bool SaveShare::saving(double now)
{
    if (!m_save_deadline || now < m_next_check)
    {
        return m_save_deadline.has_value();
    }
    m_next_check = now + k_save_poll;
    if (fresh_save_on_disk())
    {
        m_save_deadline.reset();
        log_info("saves", "saved the world for the joiner");
        return false;
    }
    if (now > *m_save_deadline)
    {
        m_save_deadline.reset();
        log_warn("saves", std::format("the game wrote no save within {:.0f} s; sending the newest one there is",
                                      k_save_wait));
        return false;
    }
    return true;
}

bool SaveShare::fresh_save_on_disk() const
{
    const auto dir = platform::default_save_dir();
    const auto newest = dir.empty() ? std::nullopt : platform::pick_host_save(dir, m_save_started, "");
    std::error_code ec;
    return newest && std::filesystem::last_write_time(*newest, ec) >= m_save_started && !ec;
}

} // namespace gsscoop::game
