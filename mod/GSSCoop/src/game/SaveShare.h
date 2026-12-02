#pragma once
// Host: reads the save that holds the world being hosted, for clients that load it before joining.
// Game thread only.
#include "core/Types.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace gsscoop::game
{

class HookRegistry;

class SaveShare
{
  public:
    struct Save
    {
        std::shared_ptr<const core::Bytes> data;
        std::string file;
    };

    // remembers which slot the game loads (GSSGameInstance:InitLoadGame)
    void install(HookRegistry& hooks);
    void on_load_map();
    std::optional<Save> load(std::string& error) const;

  private:
    std::string m_loaded_slot;
    std::filesystem::file_time_type m_loaded_at{};
};

} // namespace gsscoop::game
