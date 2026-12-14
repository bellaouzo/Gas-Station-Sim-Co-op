#pragma once
// Host: reads the save that holds the world being hosted, for clients that load it before joining.
// Game thread only.
#include "core/Every.h"
#include "core/session/SaveFollowUp.h"
#include "core/Types.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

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

    // remembers which slot the game loads (GSSGameInstance:InitLoadGame) and notes every finished save
    void install(HookRegistry& hooks);
    void on_load_map();
    // the slot the game last started loading
    const std::string& loaded_slot() const { return m_loaded_slot; }
    // The slot the world in memory was loaded from; empty for a new game.
    const std::string& world_slot() const { return m_world_slot; }
    // Only ever a save of the world in memory: written since it loaded, or the slot it loaded from.
    std::optional<Save> load(std::string& error) const;

    // True once after each finished save.
    bool take_finished_save() { return std::exchange(m_finished_save, false); }

    // Saves the world the way F5 does, so a joiner gets it as it is now rather than as of the last
    // autosave. context is the player or the world. False if the save could not be started. force is the
    // call's ForceSave, for a second try.
    bool save_now(RC::Unreal::UObject* context, double now, bool force = false);
    // The save from save_now is not on disk yet and the wait has not run out.
    bool saving(double now);

    // Every tick. After a save made while hosting with something still in clients' hands (unsaved), saves
    // again once their hands are empty, also after the session ended.
    void follow_up(bool hosting, const std::function<std::string()>& unsaved,
                   const std::function<RC::Unreal::UObject*()>& context, double now);

  private:
    bool fresh_save_on_disk() const;
    bool autosave(RC::Unreal::UObject* context, bool force = false);

    std::string m_loaded_slot;
    std::string m_world_slot;
    bool m_slot_pending{}; // InitLoadGame ran since the last map load
    std::filesystem::file_time_type m_loaded_at{};
    std::filesystem::file_time_type m_save_started{};
    std::optional<double> m_save_deadline;
    core::Every m_check{0.2}; // the disk, for the save the joiner waits for
    bool m_game_saved{};
    bool m_finished_save{};
    core::SaveFollowUp m_follow_up;
};

} // namespace gsscoop::game
