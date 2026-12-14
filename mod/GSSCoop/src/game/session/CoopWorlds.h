#pragma once
// Host: co-op worlds, kept apart from the single-player saves (docs/systems/save.md, "Implemented: co-op
// worlds"). Hosting one backs up the single-player saves with ClientSaves' guard, writes the world's save as
// a new slot and loads it. Every save the game then makes is copied into the world's folder, and the
// single-player saves go back when the world is left, or at the next start after a crash. Game thread only.
#include "core/Every.h"
#include "core/session/CoopWorld.h"
#include "game/economy/Wallet.h"
#include "platform/WorldFolders.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class ClientSaves;

class CoopWorlds
{
  public:
    // Puts the last save of a world that was being played when the game closed or crashed into that world.
    explicit CoopWorlds(ClientSaves& saves);

    // CoopWorldList.cpp: the screen's lists, and making, renaming and deleting worlds.
    std::vector<core::MenuRow> world_rows() const;
    // The single-player saves a world can start from; reads the game's slot list.
    std::vector<core::MenuRow> save_rows() const;

    struct Done
    {
        std::string id;   // the world to show next; empty for the list
        std::string text; // for the menu
    };
    Done import_save(const std::string& slot);
    Done rename(const std::string& id, const std::string& typed);
    Done remove(const std::string& id);

    // Writes the world's save as a slot and starts loading it. False with a reason if it can't.
    bool begin_host(const std::string& id, std::string& error);
    // A map was picked for a new game that becomes a new world. False with a reason if it can't.
    bool begin_new_game(std::string& error);
    // Every tick. players: who is in the world now (the host alone without a session).
    void tick(double now, RC::Unreal::UObject* context, bool in_world, const std::string& map,
              const std::vector<std::string>& players);
    bool loading() const { return m_load.has_value(); }
    // Why the last load could not start; once.
    std::optional<std::string> take_failure();

    // Before every map load and before ClientSaves::before_map_load. loading_slot: what InitLoadGame named
    // for this load, empty for none. A world stays when the load is its own or one of its own saves.
    void on_load_map(const std::string& loading_slot, const std::string& map);
    void on_game_saved();

    bool active() const { return m_active.has_value(); }
    // The player records of the world in memory; empty when it is not a co-op world.
    std::filesystem::path records_file() const;
    // F9 would load slot, a single-player save, and leave this world.
    bool quick_load_leaves_world(const std::string& slot) const;

  private:
    struct Load
    {
        std::string id;
        std::string slot;  // empty for a new game
        std::string level; // what OpenLevel opens
        double deadline{};
        int step{}; // 0 call InitLoadGame, 1 open the level, 2 wait for the map load
    };

    static core::WorldMeta meta_of(const platform::WorldFolder& world);
    static std::string label_of(const platform::WorldFolder& world, const core::WorldMeta& meta);
    std::vector<std::string> taken_names() const;
    std::string new_id() const;
    std::optional<platform::WorldFolder> folder(const std::string& id) const;
    bool write_meta(const platform::WorldFolder& world, const core::WorldMeta& meta);
    bool arm_guard(std::string& error);
    void fail_load(const std::string& why);
    // A new game's folder is removed when the game never started.
    void drop_unstarted(const Load& load);
    void leave(bool keep_last_save);
    // Copies the newest save written since the guard was armed into the world, if it is newer than the
    // world's own. Returns its slot, or empty.
    std::string take_newest_save(const platform::WorldFolder& world);
    void read_state(double now, bool in_world);

    ClientSaves& m_saves;
    std::filesystem::path m_save_dir;
    std::filesystem::path m_root;
    std::optional<Load> m_load;
    std::optional<std::string> m_failure;
    std::optional<std::string> m_active; // the world in memory
    bool m_announced{};                  // its load was logged once the player was in it
    std::vector<std::string> m_players;  // who played in it since it loaded
    std::string m_map;
    std::optional<std::int32_t> m_day;
    std::optional<std::int64_t> m_money;
    core::Every m_read{5.0};
    Wallet m_wallet;
};

} // namespace gsscoop::game
