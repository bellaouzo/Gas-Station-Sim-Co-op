#pragma once
#include "Buildings.h"
#include "LevelStreams.h"
#include "MapUnlocks.h"
#include "core/session/Actions.h"
#include "core/session/Session.h"
#include "core/sync/BuildingSync.h"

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

// Building upgrades, bought maps and their sublevels (docs/systems/building.md, "Implemented"). The host's
// game decides every purchase; clients ask the host or, for purchase screens without a hook, report what
// their own game bought.
class BuildingShare
{
  public:
    struct Request
    {
        core::ActionId action{};
        core::NetId entity{core::k_no_entity};
        core::Bytes args;
        std::string what;  // for the log
    };

    void install(HookRegistry& hooks);
    void start(core::Role role, EntityRegistry& entities);
    void stop();

    void tick(core::Session& session, double now);
    void on_join(core::Session& session, core::PlayerId id, double now);  // host

    // client, from the host
    void on_level(const core::BuildingLevelMsg& msg, double now);
    void on_map(const core::MapUnlockedMsg& msg, double now);
    void on_level_state(const core::LevelStateMsg& msg, double now);
    void on_applied(const core::ActionAppliedMsg& applied);

    // host action handlers
    core::ActionReply on_upgrade(core::PlayerId from, std::span<const std::uint8_t> args);
    core::ActionReply on_building_bought(core::PlayerId from, core::NetId building, std::span<const std::uint8_t> args);
    core::ActionReply on_map_bought(core::PlayerId from, std::span<const std::uint8_t> args);

    // client: requests for SyncSystems to send
    std::vector<Request> take_requests() { return std::exchange(m_requests, {}); }

  private:
    bool blocks_upgrade(RC::Unreal::UObject* technology);

    void host_buildings(core::Session& session, double now);
    void host_maps(core::Session& session, double now);
    void host_levels(core::Session& session, double now);
    void track_levels(double now);

    void client_buildings(double now);
    void client_maps(double now);
    void apply_level(const core::BuildingLevelMsg& msg);
    bool apply_map(const std::string& map, bool live, double now);
    void apply_level_states(double now);

    EntityRegistry* m_entities{};
    Buildings m_buildings;
    MapUnlocks m_maps;
    LevelStreams m_streams;
    core::Role m_role{core::Role::Host};
    bool m_running{};
    double m_now{};
    double m_next_poll{};
    double m_next_levels{};
    double m_next_track{};

    // host
    core::BuildingLevels m_levels;
    core::NameSet m_unlocked;
    core::LevelTracker m_tracker;
    std::optional<std::vector<std::string>> m_last_unload;
    std::optional<std::size_t> m_last_hidden;
    bool m_camera_maps{};

    // client
    core::BuildingFollower m_follower;
    core::MapFollower m_map_follower;
    std::set<core::NetId> m_building_ids;
    std::vector<std::string> m_waiting_maps;
    std::map<std::string, core::StreamState> m_waiting_states;
    std::set<std::string> m_logged;
    std::vector<Request> m_requests;
};

} // namespace gsscoop::game
