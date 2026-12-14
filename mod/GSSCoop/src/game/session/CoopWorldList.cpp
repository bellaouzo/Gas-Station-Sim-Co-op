// CoopWorlds: the co-op screen's list of worlds and saves, and making, renaming and deleting worlds.
#include "CoopWorlds.h"
#include "game/engine/Log.h"
#include "platform/WorldSave.h"
#include "SaveSlotList.h"

#include <algorithm>
#include <format>
#include <utility>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_system = "saves";

} // namespace

std::vector<core::MenuRow> CoopWorlds::world_rows() const
{
    std::vector<std::pair<platform::WorldFolder, core::WorldMeta>> worlds;
    for (auto& world : m_root.empty() ? std::vector<platform::WorldFolder>{} : platform::list_worlds(m_root))
    {
        auto meta = meta_of(world);
        worlds.emplace_back(std::move(world), std::move(meta));
    }
    std::stable_sort(worlds.begin(), worlds.end(),
                     [](const auto& a, const auto& b) { return core::played_before(a.second, b.second); });
    std::vector<core::MenuRow> rows;
    const std::int64_t now = platform::unix_now();
    for (const auto& [world, meta] : worlds)
    {
        rows.push_back(
            {world.id, label_of(world, meta), core::world_detail(meta, world.has_save, now), world.has_save});
    }
    return rows;
}

std::vector<core::MenuRow> CoopWorlds::save_rows() const
{
    std::vector<core::MenuRow> rows;
    if (m_save_dir.empty())
    {
        return rows;
    }
    for (const auto& save : platform::importable_saves(m_save_dir, read_slot_list()))
    {
        const std::string date = core::date_text(save.real_time);
        std::string label = save.days >= 0 ? std::format("Day {}", save.days) : save.slot;
        if (!date.empty())
        {
            label += ", saved " + date;
        }
        std::string detail = save.slot;
        if (!save.level.empty())
        {
            detail += ", " + core::map_text(save.level);
        }
        if (save.has_records)
        {
            detail += ", with its co-op players' records";
        }
        rows.push_back({save.slot, label, detail, true});
    }
    return rows;
}

CoopWorlds::Done CoopWorlds::import_save(const std::string& slot)
{
    const auto saves = m_save_dir.empty() ? std::vector<platform::SaveChoice>{}
                                          : platform::importable_saves(m_save_dir, read_slot_list());
    const auto save = std::find_if(saves.begin(), saves.end(), [&](const auto& s) { return s.slot == slot; });
    if (save == saves.end())
    {
        return {{}, "That save is no longer there."};
    }
    core::WorldMeta meta;
    meta.name = core::free_world_name(taken_names());
    meta.map =
        save->level.empty() ? core::level_for_suffix(platform::level_suffix(slot)) : core::short_level(save->level);
    if (save->days >= 0)
    {
        meta.day = save->days;
    }
    meta.created = platform::unix_now();
    meta.imported_from = slot;
    const std::string id = new_id();
    std::string error;
    auto world = platform::create_world(m_root, id, core::format_world_meta(meta), error);
    if (!world || !platform::import_into(*world, m_save_dir, slot, error))
    {
        std::string ignored;
        platform::delete_world(m_root, id, ignored);
        log_warn(k_system, std::format("could not make a co-op world from {}: {}", slot, error));
        return {{}, "Could not copy that save: " + error};
    }
    log_info(k_system, std::format("made co-op world '{}' from {}{} in {}; the original save is untouched", meta.name,
                                   slot, save->has_records ? " and its player records" : "", world->dir.string()));
    return {id, std::format("Copied {} into this new world; the original save is untouched.", slot)};
}

CoopWorlds::Done CoopWorlds::rename(const std::string& id, const std::string& typed)
{
    const auto world = folder(id);
    if (!world)
    {
        return {{}, "That world is gone."};
    }
    const std::string name = core::clean_world_name(typed);
    if (name.empty())
    {
        return {id, "Type a name first."};
    }
    auto meta = meta_of(*world);
    const std::string old = label_of(*world, meta);
    meta.name = name;
    if (!write_meta(*world, meta))
    {
        return {id, "Could not save the name."};
    }
    log_info(k_system, std::format("renamed co-op world '{}' to '{}'", old, name));
    return {id, "Renamed."};
}

CoopWorlds::Done CoopWorlds::remove(const std::string& id)
{
    const auto world = folder(id);
    if (!world)
    {
        return {{}, "That world is gone."};
    }
    const std::string name = label_of(*world, meta_of(*world));
    if (m_active == id || (m_load && m_load->id == id))
    {
        return {id, "This world is in use."};
    }
    std::string error;
    if (!platform::delete_world(m_root, id, error))
    {
        log_warn(k_system, std::format("could not delete co-op world '{}': {}", name, error));
        return {id, "Could not delete it: " + error};
    }
    log_info(k_system, std::format("deleted co-op world '{}' ({}); the single-player saves are untouched", name,
                                   world->dir.string()));
    return {{}, std::format("Deleted '{}'.", name)};
}

} // namespace gsscoop::game
