// CoopWorlds: keeping a loaded world's saves in its folder, and leaving the world.
#include "ClientSaves.h"
#include "CoopWorlds.h"
#include "game/engine/Log.h"
#include "platform/PlayerFiles.h"
#include "platform/SaveGuard.h"
#include "platform/WorldSave.h"

#include <format>
#include <system_error>

namespace gsscoop::game
{
namespace
{

namespace fs = std::filesystem;

constexpr const char* k_system = "saves";

} // namespace

void CoopWorlds::leave(bool keep_last_save)
{
    const auto world = folder(*m_active);
    std::string name = *m_active;
    if (world)
    {
        auto meta = meta_of(*world);
        name = label_of(*world, meta);
        if (const std::string slot = keep_last_save ? take_newest_save(*world) : std::string(); !slot.empty())
        {
            meta.slot = slot;
            write_meta(*world, meta);
        }
    }
    log_info(k_system, std::format("left co-op world '{}'; the single-player saves go back now", name));
    platform::clear_active(m_root);
    m_active.reset();
}

std::string CoopWorlds::take_newest_save(const platform::WorldFolder& world)
{
    const auto* guard = m_saves.guard();
    if (!guard || !guard->armed())
    {
        return {};
    }
    std::error_code ec;
    const auto own = fs::exists(world.save(), ec) ? fs::last_write_time(world.save(), ec) : fs::file_time_type::min();
    for (const auto& path : platform::world_files_by_time(m_save_dir))
    {
        if (!guard->changed_since_arm(path))
        {
            continue;
        }
        if (fs::last_write_time(path, ec) <= own || ec)
        {
            return {};
        }
        std::string error;
        if (!platform::copy_whole(path, world.save(), error))
        {
            log_warn(k_system, "could not copy the save into the co-op world: " + error);
            return {};
        }
        return path.stem().string();
    }
    return {};
}

void CoopWorlds::on_game_saved()
{
    if (!m_active)
    {
        return;
    }
    const auto world = folder(*m_active);
    if (!world)
    {
        log_warn(k_system, "the game saved, but the co-op world's folder is gone");
        return;
    }
    auto meta = meta_of(*world);
    const std::string slot = take_newest_save(*world);
    meta.slot = slot.empty() ? meta.slot : slot;
    meta.map = m_map.empty() ? meta.map : m_map;
    meta.day = m_day ? m_day : meta.day;
    meta.money = m_money ? m_money : meta.money;
    core::add_names(meta.players, m_players);
    meta.last_players = m_players.empty() ? meta.last_players : m_players;
    meta.last_played = platform::unix_now();
    write_meta(*world, meta);
    if (slot.empty())
    {
        log_warn(k_system, std::format("the game saved, but no new save of co-op world '{}' was found in {}",
                                       label_of(*world, meta), m_save_dir.string()));
        return;
    }
    log_info(k_system, std::format("saved co-op world {} ({}); the single-player slots are untouched",
                                   core::world_log_text(meta), slot));
}

fs::path CoopWorlds::records_file() const
{
    return m_active && !m_root.empty() ? m_root / *m_active / "players.txt" : fs::path();
}

bool CoopWorlds::quick_load_leaves_world(const std::string& slot) const
{
    const auto* guard = m_saves.guard();
    return m_active && guard && !slot.empty() &&
           !guard->changed_since_arm(m_save_dir / (platform::slot_stem(slot) + ".sav"));
}

} // namespace gsscoop::game
