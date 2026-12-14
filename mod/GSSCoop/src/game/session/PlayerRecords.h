#pragma once
// Host: keeps a record of each client's own state (where it stands, the tools it used, the collectible cards
// it looted or picked up, its jerry can's fuel, what it held when its connection dropped) and sends it back when that
// player joins this world again, also in a later session of a save: every save gets a copy of the records beside it.
// Client: applies it. docs/systems/save.md, "Per-player records". Game thread only.
#include "core/Every.h"
#include "core/session/Actions.h"
#include "core/session/PlayerRecord.h"
#include "game/engine/CachedObject.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/quests/KeyItemGrant.h"
#include "game/SyncSystem.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace gsscoop::game
{

class CollectibleShare;
class ItemShare;
class PlayerActions;
class PuppetManager;
class ToolCarry;
class TrunkShare;

class PlayerRecords final : public SyncSystem
{
  public:
    PlayerRecords(PlayerActions& actions, const PuppetManager& puppets, ItemShare& items, const ToolCarry& tools,
                  TrunkShare& trunks, CollectibleShare& collectibles)
        : m_actions(actions), m_puppets(puppets), m_items(items), m_tools(tools), m_trunks(trunks),
          m_collectibles(collectibles)
    {
    }

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    void on_left(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

    // Host: a slot held for a dropped player is free again; what it held stays with the host.
    void on_slot_released(const core::ev::SlotReleased& e);
    // PlayerRecordFiles.cpp. Records belong to the world in memory and outlive sessions. A map load reads
    // the ones kept beside the save it loads (world_slot; empty for a new game), or a co-op world's own file
    // (world_file, empty for a plain save).
    void on_load_map(const std::string& world_slot, const std::filesystem::path& world_file);
    // After every save of this world: a copy of the records beside the file it wrote, or in the co-op world.
    void on_game_saved();

  private:
    static constexpr double k_refresh_interval = 1.0;
    static constexpr double k_apply_timeout = 30.0;
    // The host's PlayerRestore follows its Welcome at once; the can's fuel is not reported before it lands.
    static constexpr double k_first_fuel_report = 3.0;

    void refresh(SyncContext& ctx);
    void take_cards();
    void note(core::PlayerRecord& record, core::PlayerId id) const;
    std::string name_of(const core::Session& session, core::PlayerId id) const;
    core::ActionReply on_can_fuel(core::PlayerId from, std::span<const std::uint8_t> args); // host
    void on_restore(const core::PlayerRestoreMsg& msg, double now);                         // client
    void apply(double now);                                                                 // client
    bool give_tools(double now);
    bool give_items(double now);
    bool give_cards(double now);
    bool give_can_fuel(double now);
    bool take_out_held_tool(double now);
    void finish();
    void report_can_fuel(SyncContext& ctx); // client

    PlayerActions& m_actions;
    const PuppetManager& m_puppets;
    ItemShare& m_items;
    const ToolCarry& m_tools;
    TrunkShare& m_trunks;
    CollectibleShare& m_collectibles;
    core::PlayerBook m_book;                        // host
    std::map<core::PlayerId, std::uint64_t> m_keys; // host: players in the session
    std::map<core::PlayerId, std::uint64_t> m_held; // host: dropped players whose slot is held
    core::Every m_refresh{k_refresh_interval};
    bool m_joined_world{};              // this machine joined the world in memory as a client; its records aren't kept
    std::filesystem::path m_world_file; // the co-op world's records; empty for a plain save
    std::optional<core::PlayerRestoreMsg> m_restore; // client: being applied
    double m_restore_until{};
    bool m_moved{};
    std::size_t m_next_tool{};
    std::size_t m_tools_given{};
    std::size_t m_cards_given{};
    std::optional<bool> m_fuel_given;   // nullopt until tried
    std::optional<bool> m_tool_in_hand; // nullopt until tried
    std::vector<std::string> m_picked;
    std::vector<std::string> m_problems;
    double m_report_after{};              // client
    std::optional<float> m_reported_fuel; // client: the can's fuel the host last got
    bool m_fuel_unreadable{};             // client: logged once
    KeyItemGrant m_grants;
    SingletonCache m_singletons;
    ReplicaSpawner m_card_classes;
};

} // namespace gsscoop::game
