#pragma once
// Keeps a client's own saves out of co-op (platform::SaveGuard) and logs what it did. Game thread only.
#include "platform/SaveGuard.h"

#include <optional>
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
    // Puts them back for good, before the next world can read a save.
    void before_map_load();

  private:
    void restore(std::string_view when);

    bool m_enabled;
    std::optional<platform::SaveGuard> m_guard;  // empty when the save folder is unknown
};

} // namespace gsscoop::game
