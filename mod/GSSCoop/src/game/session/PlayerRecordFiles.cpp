// PlayerRecords: the copy of the records kept beside each save of the world.
#include "game/customers/TrunkShare.h"
#include "game/engine/Log.h"
#include "platform/PlayerFiles.h"
#include "platform/SaveGuard.h"
#include "platform/WorldFolders.h"
#include "PlayerRecords.h"

#include <format>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_system = "saves";

} // namespace

void PlayerRecords::on_load_map(const std::string& world_slot, const std::filesystem::path& world_file)
{
    // A session still running ends right after this; nothing of it belongs to the next world.
    m_book.clear();
    m_keys.clear();
    m_held.clear();
    m_trunks.take_card_grants();
    m_joined_world = false;
    m_world_file = world_file;
    const auto dir = platform::default_save_dir();
    const auto text = !world_file.empty() ? platform::read_file(world_file)
                      : dir.empty()       ? std::nullopt
                                          : platform::read_player_file(dir, world_slot);
    if (text)
    {
        m_book.load(core::parse_records(*text));
    }
}

void PlayerRecords::on_game_saved()
{
    if (m_joined_world || m_book.empty())
    {
        return;
    }
    std::string error;
    if (!m_world_file.empty())
    {
        if (!platform::write_file(m_world_file, core::format_records(m_book), error))
        {
            log_warn(k_system, "could not keep the player records in the co-op world: " + error);
            return;
        }
        log_info(k_system, std::format("kept the records of {} player(s) in the co-op world", m_book.records().size()));
        return;
    }
    const auto dir = platform::default_save_dir();
    const auto slot = dir.empty() ? std::nullopt : platform::newest_world_slot(dir);
    if (!slot)
    {
        log_warn(k_system, "the game saved, but no save file was found to keep the player records beside");
        return;
    }
    if (!platform::write_player_file(dir, *slot, core::format_records(m_book), error))
    {
        log_warn(k_system, std::format("could not keep the player records beside {}: {}", *slot, error));
        return;
    }
    const int pruned = platform::prune_player_files(dir);
    log_info(k_system, std::format("kept the records of {} player(s) beside {}{}", m_book.records().size(), *slot,
                                   pruned > 0 ? std::format("; removed {} for saves that are gone", pruned) : ""));
}

} // namespace gsscoop::game
