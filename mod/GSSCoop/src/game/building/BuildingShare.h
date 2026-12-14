#pragma once
#include "Buildings.h"
#include "core/Every.h"
#include "core/protocol/ActionMessages.h"
#include "core/protocol/BuildingMessages.h"
#include "core/session/Actions.h"
#include "core/sync/BuildingSync.h"
#include "core/sync/DecorationSync.h"
#include "core/sync/MapPurchase.h"
#include "core/sync/PurchaseRefusal.h"
#include "Decorations.h"
#include "game/quests/LocalAchievements.h"
#include "game/SyncSystem.h"
#include "LevelStreams.h"
#include "MapPurchases.h"
#include "MapUnlocks.h"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace gsscoop::game
{

class EntityRegistry;
class HookRegistry;
class Notices;
class PlayerActions;

// Building upgrades, bought maps and their sublevels (docs/systems/building.md, "Implemented"). The host's
// game decides every purchase; clients ask the host (tech tree, decorations, campers) or, for purchase
// screens without a hook, report what their own game bought.
class BuildingShare final : public SyncSystem
{
  public:
    struct Request
    {
        core::ActionId action{};
        core::NetId entity{core::k_no_entity};
        core::Bytes args;
        std::string what;        // for the log
        std::string map;         // a decoration or camper being bought, until the host answers
        std::string achievement; // the tech tree node's, granted here once the host accepts
    };

    BuildingShare(PlayerActions& actions, Notices& notices) : m_actions(actions), m_notices(notices) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;

    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host

    // Host or no session: the Host tools' unlock, the same as a bought map. Returns why not, or empty.
    std::string unlock_for_host_tools(const std::string& map, double now);
    bool can_unlock_now(const std::string& map, double now);

    // The desync check's sublevel set (core/sync/LevelSet.h). nullopt while not running, before any
    // streaming level was found, or while the PC screen is open: its decoration and camper screens load
    // previews for this player only.
    std::optional<std::vector<core::LevelShown>> level_set(double now);
    // client: the host's state for these sublevels
    void follow_levels(const std::vector<core::LevelStateMsg>& states, double now);

  private:
    // client, from the host
    void on_level(const core::BuildingLevelMsg& msg, double now);
    void on_map(const core::MapUnlockedMsg& msg, double now);
    void on_level_state(const core::LevelStateMsg& msg, double now);
    void on_applied(const core::ActionAppliedMsg& applied);

    // host action handlers
    core::ActionReply on_upgrade(core::PlayerId from, std::span<const std::uint8_t> args);
    core::ActionReply on_building_bought(core::PlayerId from, core::NetId building, std::span<const std::uint8_t> args);
    core::ActionReply on_map_bought(core::PlayerId from, std::span<const std::uint8_t> args);
    core::ActionReply on_buy(core::PlayerId from, std::span<const std::uint8_t> args, bool camper);
    core::ActionReply on_toggle(core::PlayerId from, std::span<const std::uint8_t> args);
    // Adds the map on the host and streams it in. Returns an empty string when done, else why not.
    std::string unlock_map(const std::string& map);
    bool can_unlock(const std::string& map);

    void install_buys(HookRegistry& hooks);
    void install_decorations();
    // client: true skips the screen's own purchase
    bool blocks_decoration(RC::Unreal::UObject* screen);
    bool blocks_camper(RC::Unreal::UObject* screen);
    bool ask_to_buy(const core::MapOffer& offer, bool camper);

    bool blocks_upgrade(RC::Unreal::UObject* technology);
    void poll(SyncContext& ctx);
    // client: asks the host for what this machine's game tried to buy
    void send_requests(SyncContext& ctx);
    core::ActionDone purchase_done(Request request);
    // client: what the game's own purchase would have granted this player, once the host accepted it
    void grant_purchase(core::ActionId action, const std::string& what, const std::string& map,
                        const std::string& achievement);
    void tell_refusal(const std::string& what, const core::ActionOutcome& outcome, bool reported);

    void host_buildings(SyncContext& ctx, double now);
    void host_maps(SyncContext& ctx, double now);
    void host_levels(SyncContext& ctx, double now);
    void host_hidden(SyncContext& ctx, std::vector<std::string> hidden);
    void track_levels(double now);

    void client_buildings(double now);
    void client_maps(double now);
    void apply_level(const core::BuildingLevelMsg& msg);
    bool apply_map(const std::string& map, bool live, double now);
    void apply_level_states(double now);
    void on_hidden(const core::DecorationsHiddenMsg& msg, double now);
    void client_hidden(double now);
    void send_toggles(SyncContext& ctx);
    // The game's own hide or show of an owned decoration, on the camera that has it.
    bool apply_toggle(const core::DecorationToggle& toggle);

    PlayerActions& m_actions;
    Notices& m_notices;
    EntityRegistry* m_entities{};
    Buildings m_buildings;
    MapUnlocks m_maps;
    MapPurchases m_purchases{m_buildings};
    LevelStreams m_streams;
    Decorations m_decorations;
    double m_now{};
    core::Every m_poll{0.5};
    core::Every m_send_levels{1.0};
    core::Every m_track{2.0};

    // host
    core::BuildingLevels m_levels;
    core::NameSet m_unlocked;
    core::LevelTracker m_tracker;
    std::optional<std::vector<std::string>> m_last_unload;
    std::optional<std::vector<std::string>> m_last_hidden; // sent to everyone
    bool m_camera_maps{};

    // client
    core::BuildingFollower m_follower;
    core::MapFollower m_map_follower;
    std::set<core::NetId> m_building_ids;
    std::vector<std::string> m_waiting_maps;
    std::map<std::string, core::StreamState> m_waiting_states;
    std::set<std::string> m_logged;
    std::optional<double> m_upgraded_at; // when this game last took a host level by upgrading
    std::vector<Request> m_requests;
    core::PendingBuys m_pending;
    core::HiddenFollower m_hidden;
    std::vector<core::DecorationToggle> m_toggle_requests;
    LocalAchievements m_achievements{"building"};
};

} // namespace gsscoop::game
