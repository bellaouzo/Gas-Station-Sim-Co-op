#include "SaveShare.h"

#include "core/protocol/WorldMessages.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "platform/SaveGuard.h"
#include "platform/WorldSave.h"

#include <chrono>
#include <cstdint>
#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_init_load_game = "/Script/GSS2.GSSGameInstance:InitLoadGame";
// Fires once at the end of every save, autosaves and F5 included (traced).
constexpr const char* k_save_progress =
    "/Game/Blueprints/GSSGameInstance_BP.GSSGameInstance_BP_C:OnSaveGameProgressUpdated_Event_0";
constexpr double k_save_wait = 5.0; // the client allows 10 s past its connect timeout for the answer
constexpr double k_save_poll = 0.2;
// File times come from a clock that only ticks every 15 ms or so, so a file written right after now()
// can look older than it.
constexpr auto k_clock_slack = std::chrono::seconds(2);

struct RawString
{
    const wchar_t* data;
    std::int32_t num; // characters, with the terminator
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
        m_slot_pending = true;
        log_info("saves", "the game is loading save slot " + m_loaded_slot);
    });
    hooks.post(k_save_progress, "saves", [this](HookCall& call) {
        if (call.get<bool>("SaveGameCompleted").value_or(false))
        {
            m_game_saved = true;
            m_finished_save = true;
        }
    });
}

void SaveShare::on_load_map()
{
    m_loaded_at = std::filesystem::file_time_type::clock::now();
    m_world_slot = std::exchange(m_slot_pending, false) ? m_loaded_slot : std::string();
    m_game_saved = false;
    m_finished_save = false;
    if (m_follow_up.waiting())
    {
        log_warn("saves", "a map is loading before the save could be made again; the last save misses what "
                          "clients had in their hands");
    }
    m_follow_up.reset();
}

std::optional<SaveShare::Save> SaveShare::load(std::string& error) const
{
    const auto dir = platform::default_save_dir();
    const auto path = dir.empty() ? std::nullopt : platform::pick_host_save(dir, m_loaded_at, m_world_slot);
    if (!path)
    {
        error = m_world_slot.empty() ? "this new game has no save yet" : "no save of this world found";
        return std::nullopt;
    }
    auto data = platform::read_save(*path, core::k_max_world_size);
    if (data.empty())
    {
        error = "could not read " + path->filename().string();
        return std::nullopt;
    }
    const std::string file = path->filename().string();
    log_info("saves", std::format("sharing {} ({} bytes; world loaded from '{}')", file, data.size(),
                                  m_world_slot.empty() ? std::string("a new game") : m_world_slot));
    return Save{std::make_shared<const core::Bytes>(std::move(data)), file};
}

bool SaveShare::save_now(RC::Unreal::UObject* context, double now, bool force)
{
    if (m_save_deadline && now <= *m_save_deadline)
    {
        return true; // one save serves everyone who asked meanwhile
    }
    m_save_started = std::filesystem::file_time_type::clock::now() - k_clock_slack;
    if (!autosave(context, force))
    {
        log_warn("saves", "could not save before sending the world; sending the last save of it, if any");
        return false;
    }
    m_save_deadline = now + k_save_wait;
    m_next_check = now;
    return true;
}

// F5 calls this with the player and no quest; the save is written before it returns.
bool SaveShare::autosave(RC::Unreal::UObject* context, bool force)
{
    auto* library = find_object_as<RC::Unreal::UObject>(STR("/Script/GSS2.Default__GameManagerLibrary"));
    if (!library || !context)
    {
        log_warn("saves", "GameManagerLibrary or the player not found; can't save");
        return false;
    }
    FunctionCall save(library, STR("AutoSave"));
    save.set("WorldContextObject", context);
    save.set("ForceSave", force);
    if (!save.invoke())
    {
        log_warn("saves", "could not call GameManagerLibrary:AutoSave");
        return false;
    }
    return true;
}

void SaveShare::follow_up(bool hosting, const std::function<std::string()>& unsaved,
                          const std::function<RC::Unreal::UObject*()>& context, double now)
{
    if (std::exchange(m_game_saved, false) && (hosting || m_follow_up.waiting()))
    {
        const std::string missing = hosting ? unsaved() : std::string();
        m_follow_up.on_game_saved(!missing.empty());
        log_info("saves", missing.empty() ? std::string("the game saved; nothing was left in clients' hands")
                                          : std::format("the game saved while clients still had {}; saving again "
                                                        "once they put it down",
                                                        missing));
    }
    if (!m_follow_up.waiting() || !m_follow_up.due(hosting && !unsaved().empty(), now))
    {
        return;
    }
    if (!autosave(context()))
    {
        m_follow_up.failed(now);
        log_warn("saves", std::format("could not save again; trying again in {:.0f} s", core::SaveFollowUp::k_retry));
        return;
    }
    m_follow_up.started();
    log_info("saves", "clients put everything down; saved again");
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
        log_warn("saves",
                 std::format("the game wrote no save within {:.0f} s; sending the last save of this world, if any",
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
