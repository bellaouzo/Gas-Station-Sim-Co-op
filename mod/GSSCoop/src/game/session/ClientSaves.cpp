#include "ClientSaves.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "platform/WorldSave.h"

#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <format>
#include <utility>

namespace gsscoop::game
{

using namespace RC::Unreal;

namespace
{

// The game reads SaveSlots.sav once at startup and Continue uses that copy, so after the files change
// under it the copy has to be read again, or Continue asks for a file that is gone and loads a blank world.
bool reload_slot_list()
{
    auto* instance = UObjectGlobals::FindFirstOf(STR("GSSGameInstance"));
    auto* statics = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr,
                                                               STR("/Script/Engine.Default__GameplayStatics"));
    auto** slots = instance ? instance->GetValuePtrByPropertyNameInChain<UObject*>(STR("SaveSlots")) : nullptr;
    if (!slots || !statics)
    {
        return false;
    }
    FunctionCall load(statics, STR("LoadGameFromSlot"));
    load.set_string("SlotName", L"SaveSlots");
    load.set<std::int32_t>("UserIndex", 0);
    if (!load.invoke())
    {
        return false;
    }
    auto* loaded = load.get<UObject*>("ReturnValue").value_or(nullptr);
    if (!loaded)
    {
        return false;
    }
    *slots = loaded;
    return true;
}

} // namespace

ClientSaves::ClientSaves(bool enabled) : m_enabled(enabled)
{
    const auto save_dir = platform::default_save_dir();
    if (save_dir.empty())
    {
        return;
    }
    m_guard.emplace(save_dir, save_dir.parent_path() / "GSSCoop");
    if (m_guard->armed())
    {
        log_info("saves", "your saves from an earlier co-op session are backed up; they go back before the next map loads");
    }
}

bool ClientSaves::before_join()
{
    return !m_enabled || arm(false);
}

bool ClientSaves::arm(bool forced)
{
    if (!m_guard)
    {
        log_error("saves", forced ? std::string("can't find your save folder (LOCALAPPDATA is not set), so "
                                                "the host's world can't be loaded")
                                  : std::string("can't find your save folder (LOCALAPPDATA is not set), so not "
                                                "joining. Set ProtectMySaves=off in GSSCoop.ini to join anyway."));
        return false;
    }
    const auto result = m_guard->arm();
    if (!result.ok)
    {
        log_error("saves", "could not back up your saves, so not joining: " + result.error);
        return false;
    }
    if (result.files > 0)
    {
        log_info("saves", std::format("backed up {} save files; they go back when you leave", result.files));
    }
    return true;
}

void ClientSaves::after_leave()
{
    if (!m_guard || !m_guard->armed())
    {
        return;
    }
    restore("on leaving");
    if (m_guard->arm().ok)
    {
        log_info("saves", "anything the game saves before you return to the menu or load a save is set aside");
    }
}

void ClientSaves::before_map_load()
{
    if (std::exchange(m_skip_next_restore, false))
    {
        log_info("saves", "loading the host's world; your own saves go back when you leave");
        return;
    }
    restore("before the map loads");
}

bool ClientSaves::has_save_to_join() const
{
    const auto dir = platform::default_save_dir();
    return dir.empty() || platform::has_loadable_save(dir);
}

bool ClientSaves::write_host_world(std::span<const std::uint8_t> data, std::string_view host_file)
{
    if (!arm(true))
    {
        return false;
    }
    const auto written = platform::write_over_world_saves(platform::default_save_dir(), data, host_file);
    if (!written.error.empty())
    {
        log_error("saves", "could not write the host's save: " + written.error);
        restore("after the failed write");
        return false;
    }
    log_info("saves", std::format("wrote the host's save ({} bytes) over {} of your save files, which are backed up",
                                  data.size(), written.files));
    m_skip_next_restore = true;
    return true;
}

void ClientSaves::cancel_host_world()
{
    m_skip_next_restore = false;
    restore("since the host's world was not loaded");
}

void ClientSaves::restore(std::string_view when)
{
    if (!m_guard || !m_guard->armed() || m_guard->held_by_other_instance())
    {
        return;
    }
    const auto result = m_guard->restore();
    if (!result.ok)
    {
        log_error("saves", std::format("could not put your saves back {} ({}); trying again at the next map load",
                                       when, result.error));
        return;
    }
    log_info("saves", std::format("your own saves are back {} ({} files put back)", when, result.files));
    if (result.set_aside > 0)
    {
        log_info("saves", std::format("{} saves written during co-op were moved to {}", result.set_aside,
                                      m_guard->set_aside_root().string()));
    }
    if (!reload_slot_list())
    {
        log_warn("saves", "could not reload the save list; restart the game before using Continue");
    }
}

} // namespace gsscoop::game
