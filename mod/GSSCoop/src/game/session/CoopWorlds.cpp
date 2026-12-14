#include "CoopWorlds.h"

#include "ClientSaves.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "platform/PlayerFiles.h"
#include "platform/SaveGuard.h"
#include "platform/WorldSave.h"
#include "SaveLoad.h"
#include "SaveSlotList.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <system_error>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

namespace fs = std::filesystem;

constexpr const char* k_system = "saves";
constexpr double k_open_delay = 1.0;     // F9 opens the level 3 s after InitLoadGame; 1 s shows the load screen
constexpr double k_open_timeout = 15.0;  // OpenLevel ran but no map load followed
constexpr double k_new_game_wait = 30.0; // a map was picked but no map load followed
constexpr double k_read_interval = 5.0;
constexpr const char* k_default_level = "DemoMapka";

// FTimeStruct (GSS2.hpp): Minutes +0, Hours +4, Days +8, TimeOfDay +0xC.
struct RawTime
{
    std::int32_t minutes;
    std::int32_t hours;
    std::int32_t days;
    float time_of_day;
};
static_assert(sizeof(RawTime) == 0x10);

bool is_menu(const std::string& map)
{
    return map.starts_with("Menu");
}

} // namespace

CoopWorlds::CoopWorlds(ClientSaves& saves) : m_saves(saves), m_save_dir(platform::default_save_dir())
{
    if (m_save_dir.empty())
    {
        return;
    }
    m_root = platform::worlds_root(m_save_dir);
    const auto id = platform::active_world(m_root);
    const auto* guard = m_saves.guard();
    if (!id || (guard && guard->held_by_other_instance()))
    {
        return; // the instance that holds the backup is still running that world
    }
    const auto world = folder(*id);
    if (world && guard && guard->armed())
    {
        auto meta = meta_of(*world);
        const std::string slot = take_newest_save(*world);
        if (!slot.empty())
        {
            meta.slot = slot;
            write_meta(*world, meta);
        }
        log_info(k_system, slot.empty() ? std::format("the game closed while co-op world '{}' was loaded; its last "
                                                      "save was already in its folder",
                                                      label_of(*world, meta))
                                        : std::format("the game closed while co-op world '{}' was loaded; kept its "
                                                      "last save ({}) in its folder",
                                                      label_of(*world, meta), slot));
    }
    platform::clear_active(m_root);
}

core::WorldMeta CoopWorlds::meta_of(const platform::WorldFolder& world)
{
    return core::parse_world_meta(world.meta_text);
}

std::string CoopWorlds::label_of(const platform::WorldFolder& world, const core::WorldMeta& meta)
{
    return meta.name.empty() ? world.id : meta.name;
}

std::vector<std::string> CoopWorlds::taken_names() const
{
    std::vector<std::string> names;
    for (const auto& world : platform::list_worlds(m_root))
    {
        names.push_back(meta_of(world).name);
    }
    return names;
}

std::string CoopWorlds::new_id() const
{
    return core::make_world_id(platform::time_stamp(), [&](const std::string& name) {
        std::error_code ec;
        return fs::exists(m_root / name, ec);
    });
}

std::optional<platform::WorldFolder> CoopWorlds::folder(const std::string& id) const
{
    return m_root.empty() ? std::nullopt : platform::find_world(m_root, id);
}

bool CoopWorlds::write_meta(const platform::WorldFolder& world, const core::WorldMeta& meta)
{
    std::string error;
    if (!platform::write_file(world.meta(), core::format_world_meta(meta), error))
    {
        log_warn(k_system, "could not update the co-op world's facts: " + error);
        return false;
    }
    return true;
}

bool CoopWorlds::arm_guard(std::string& error)
{
    auto* guard = m_saves.guard();
    if (!guard || m_root.empty())
    {
        error = "the save folder was not found (LOCALAPPDATA is not set)";
        return false;
    }
    if (guard->held_by_other_instance())
    {
        error = "another running copy of the game has your saves backed up";
        return false;
    }
    const auto result = guard->arm();
    if (!result.ok)
    {
        error = "could not back up your single-player saves: " + result.error;
        return false;
    }
    if (result.files > 0)
    {
        log_info(k_system, std::format("backed up {} single-player save files; they go back when you leave the "
                                       "co-op world",
                                       result.files));
    }
    return true;
}

bool CoopWorlds::begin_host(const std::string& id, std::string& error)
{
    const auto world = folder(id);
    if (m_load || m_active)
    {
        error = "a co-op world is already loaded";
        return false;
    }
    if (!world || !world->has_save)
    {
        error = world ? "this world has no save yet" : "that world is gone";
        return false;
    }
    if (!arm_guard(error))
    {
        return false;
    }
    const auto meta = meta_of(*world);
    std::string suffix = platform::level_suffix(meta.slot.empty() ? meta.imported_from : meta.slot);
    const std::string slot = platform::free_slot_name(m_save_dir, suffix);
    if (!platform::copy_whole(world->save(), m_save_dir / (slot + ".sav"), error))
    {
        m_saves.put_back("since the co-op world could not be loaded");
        return false;
    }
    std::string level = meta.map.empty() ? core::level_for_suffix(suffix) : meta.map;
    m_load = Load{id, slot, level.empty() ? std::string(k_default_level) : level, 0.0, 0};
    log_info("session", std::format("hosting co-op world {} from slot {}; your single-player saves are backed up and "
                                    "go back when you leave it",
                                    core::world_log_text(meta), slot));
    return true;
}

bool CoopWorlds::begin_new_game(std::string& error)
{
    if (m_load || m_active)
    {
        error = "a co-op world is already loaded";
        return false;
    }
    if (!arm_guard(error))
    {
        return false;
    }
    core::WorldMeta meta;
    meta.name = core::free_world_name(taken_names());
    meta.created = platform::unix_now();
    const std::string id = new_id();
    if (!platform::create_world(m_root, id, core::format_world_meta(meta), error))
    {
        m_saves.put_back("since the co-op world could not be made");
        return false;
    }
    m_load = Load{id, {}, {}, 0.0, 0};
    log_info("session", std::format("starting co-op world '{}' with a new game; your single-player saves are backed "
                                    "up and go back when you leave it",
                                    meta.name));
    return true;
}

std::optional<std::string> CoopWorlds::take_failure()
{
    return std::exchange(m_failure, std::nullopt);
}

void CoopWorlds::fail_load(const std::string& why)
{
    const Load load = *m_load;
    m_load.reset();
    log_warn("session", "could not load the co-op world: " + why);
    m_failure = "Could not load the world: " + why;
    m_saves.put_back("since the co-op world was not loaded");
    drop_unstarted(load);
}

void CoopWorlds::drop_unstarted(const Load& load)
{
    const auto world = folder(load.id);
    std::string ignored;
    if (load.slot.empty() && world && !world->has_save)
    {
        platform::delete_world(m_root, load.id, ignored); // the new game never started; its folder is empty
    }
}

void CoopWorlds::tick(double now, RC::Unreal::UObject* context, bool in_world, const std::string& map,
                      const std::vector<std::string>& players)
{
    if (m_load && m_load->slot.empty() && m_load->deadline == 0.0)
    {
        m_load->deadline = now + k_new_game_wait;
    }
    if (m_load && m_load->slot.empty() && now > m_load->deadline)
    {
        fail_load("the new game never started loading");
    }
    if (m_load && !m_load->slot.empty())
    {
        Load& load = *m_load;
        if (load.step == 0)
        {
            load.step = begin_save_load(load.slot) ? 1 : -1;
            load.deadline = now + k_open_delay;
            if (load.step < 0)
            {
                fail_load("the game's load call is missing");
            }
        }
        else if (load.step == 1 && now >= load.deadline)
        {
            load.step = 2;
            load.deadline = now + k_open_timeout;
            if (!open_level(context, load.level))
            {
                fail_load("could not open " + load.level);
            }
        }
        else if (load.step == 2 && now > load.deadline)
        {
            fail_load("the level never started loading");
        }
    }
    if (!m_active)
    {
        return;
    }
    core::add_names(m_players, players);
    if (!map.empty() && !is_menu(map))
    {
        m_map = map;
    }
    read_state(now, in_world);
    if (!in_world || std::exchange(m_announced, true))
    {
        return;
    }
    if (const auto world = folder(*m_active))
    {
        auto meta = meta_of(*world);
        meta.map = m_map.empty() ? meta.map : m_map;
        core::add_names(meta.players, m_players);
        meta.last_players = m_players;
        meta.last_played = platform::unix_now();
        write_meta(*world, meta);
        log_info(k_system, std::format("co-op world '{}' is loaded; its saves go to {} and the single-player saves "
                                       "stay as they were",
                                       label_of(*world, meta), world->dir.string()));
    }
}

void CoopWorlds::read_state(double now, bool in_world)
{
    if (!in_world || now < m_next_read)
    {
        return;
    }
    m_next_read = now + k_read_interval;
    if (const auto money = m_wallet.read(now))
    {
        m_money = std::llround(*money);
    }
    RC::Unreal::UObject* state = find_first_of(STR("GSSGameState"));
    const auto* time = state ? state->GetValuePtrByPropertyNameInChain<RawTime>(STR("TimeStruct")) : nullptr;
    if (time && time->days >= 0)
    {
        m_day = time->days;
    }
}

void CoopWorlds::on_load_map(const std::string& loading_slot, const std::string& map)
{
    if (m_load)
    {
        const Load load = *std::exchange(m_load, std::nullopt);
        const bool ours = load.slot.empty() ? loading_slot.empty()
                                            : platform::slot_stem(loading_slot) == platform::slot_stem(load.slot);
        if (is_menu(map) || !ours)
        {
            log_warn("session", std::format("another map load came before the co-op world's ({}{}); not loading it",
                                            map, loading_slot.empty() ? "" : ", slot " + loading_slot));
            m_failure = "The world did not load.";
            drop_unstarted(load);
            return; // ClientSaves puts the single-player saves back at this load
        }
        m_active = load.id;
        m_announced = false;
        m_players.clear();
        m_map = map;
        m_day.reset();
        m_money.reset();
        platform::mark_active(m_root, load.id);
        m_saves.keep_next_load("loading the co-op world; your single-player saves go back when you leave it");
        return;
    }
    if (!m_active)
    {
        return;
    }
    if (m_saves.keeping_next_load())
    {
        log_info(k_system, "joining another game; left the co-op world");
        leave(false); // what was written is the other host's world, not this one's
        return;
    }
    const auto* guard = m_saves.guard();
    const fs::path file = m_save_dir / (platform::slot_stem(loading_slot) + ".sav");
    if (!is_menu(map) && !loading_slot.empty() && guard && guard->changed_since_arm(file))
    {
        m_announced = false;
        m_saves.keep_next_load(std::format("loading {}, a save of the co-op world; your single-player saves stay "
                                           "backed up",
                                           platform::slot_stem(loading_slot)));
        return;
    }
    leave(true);
}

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
