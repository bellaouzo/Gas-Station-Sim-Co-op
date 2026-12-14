#pragma once
// Keeps a player's own saves out of co-op (platform::SaveGuard) and logs what it did: a client's while it
// is in the host's world, a host's while it plays a co-op world (CoopWorlds). Game thread only.
#include "platform/SaveGuard.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace gsscoop::game
{

class ClientSaves
{
  public:
    // Finds the save folder and mentions a backup left by an earlier crash.
    explicit ClientSaves(bool enabled);

    // Backs the saves up. False means don't join: the backup failed.
    bool before_join();
    // Puts them back, and keeps guarding: the world in memory is still co-op state.
    void after_leave();
    // Puts them back for good, before the next world can read a save. Skipped once after write_host_world.
    void before_map_load();

    // What the menu's Continue needs. True when the save folder is unknown, so it never blocks a join.
    bool has_save_to_join() const;
    // A backup of this player's own saves still waits to be put back.
    bool guarding() const { return m_guard && m_guard->armed(); }
    // Backs up the saves (even with ProtectMySaves=off, as they are about to be overwritten), then writes
    // the host's save as a slot of its own and over the saves for the same level. Returns that slot.
    std::optional<std::string> write_host_world(std::span<const std::uint8_t> data, std::string_view host_file);
    // The host's world was written but won't be loaded after all.
    void cancel_host_world();

    // The next map load keeps the saves set aside (it loads co-op state); why is logged then.
    void keep_next_load(std::string why);
    bool keeping_next_load() const { return !m_keep_reason.empty(); }
    // Puts the saves back now, if a backup waits.
    void put_back(std::string_view when) { restore(when); }
    // Empty when the save folder is unknown.
    platform::SaveGuard* guard() { return m_guard ? &*m_guard : nullptr; }
    const platform::SaveGuard* guard() const { return m_guard ? &*m_guard : nullptr; }

  private:
    void restore(std::string_view when);

    bool arm(bool forced);

    bool m_enabled;
    std::string m_keep_reason;                  // the next map load skips the restore, and logs this
    std::optional<platform::SaveGuard> m_guard; // empty when the save folder is unknown
};

} // namespace gsscoop::game
