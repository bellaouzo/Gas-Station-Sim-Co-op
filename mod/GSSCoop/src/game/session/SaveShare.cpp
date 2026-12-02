#include "SaveShare.h"

#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "core/protocol/WorldMessages.h"
#include "platform/SaveGuard.h"
#include "platform/WorldSave.h"

#include <cstdint>
#include <format>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_init_load_game = "/Script/GSS2.GSSGameInstance:InitLoadGame";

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

} // namespace gsscoop::game
