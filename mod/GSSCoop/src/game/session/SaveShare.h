#pragma once
// Host: reads the save that holds the world being hosted, for clients that load it before joining.
// Game thread only.
#include "core/Types.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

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
    // the slot the game last started loading
    const std::string& loaded_slot() const { return m_loaded_slot; }
    std::optional<Save> load(std::string& error) const;

    // Saves the world the way F5 does, so a joiner gets it as it is now rather than as of the last
    // autosave. context is the player or the world. False if the save could not be started.
    bool save_now(RC::Unreal::UObject* context, double now);
    // The save from save_now is not on disk yet and the wait has not run out.
    bool saving(double now);

  private:
    bool fresh_save_on_disk() const;

    std::string m_loaded_slot;
    std::filesystem::file_time_type m_loaded_at{};
    std::filesystem::file_time_type m_save_started{};
    std::optional<double> m_save_deadline;
    double m_next_check{};
};

} // namespace gsscoop::game
