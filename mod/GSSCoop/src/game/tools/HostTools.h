#pragma once
// The game-thread side of the Host tools tab ([Debug] HostTools): builds the rows, runs what the tab
// asks for in this machine's game and publishes the result. Everything happens in the host's own game,
// so clients get it through the normal syncs. Game thread only.
#include "BuildingTools.h"
#include "CarWashTools.h"
#include "ChallengeTools.h"
#include "CheatTools.h"
#include "core/Every.h"
#include "core/tools/ToolLog.h"
#include "CustomerTools.h"
#include "EconomyTools.h"
#include "EventTools.h"
#include "FeatureTools.h"
#include "game/mirror/MirrorTargets.h"
#include "game/ui/HostToolsBridge.h"
#include "GarageTools.h"
#include "KeyItemTools.h"
#include "LotteryTools.h"
#include "MailTools.h"
#include "MaintenanceTools.h"
#include "ProductTools.h"
#include "SaveTools.h"
#include "WorkerTools.h"
#include "WorldTools.h"

#include <array>
#include <optional>
#include <string>

namespace gsscoop::game
{

class HostTools
{
  public:
    struct Frame
    {
        double now{};
        bool in_world{}; // a save is loaded and the player exists
        bool client{};   // joined someone else's game
        RC::Unreal::UObject* controller{};
        RC::Unreal::UObject* pawn{};
        RC::Unreal::UWorld* world{};
        std::vector<core::PlayerView> players; // the others in the session
        const PuppetManager* puppets{};
    };

    // bridge must outlive this
    HostTools(HostToolsBridge& bridge, BuildingShare& building, std::string test_save);

    void tick(const Frame& frame);
    void on_load_map();
    // A backup folder the player asked to restore, once.
    std::optional<std::string> take_restore() { return m_saves.take_request(); }
    // The controller's restore reports back here, so it shows in the tab's log.
    void note(const std::string& text);

  private:
    ToolContext context(const Frame& frame);
    void run(const ToolContext& ctx, const tools_cmd::Run& run, bool in_world);
    void undo(const ToolContext& ctx, std::uint32_t entry);
    // Logs a finished row to UE4SS.log and the panel.
    void record(ToolResult& result, const std::string& id);
    void publish(const ToolContext& ctx, const Frame& frame);

    HostToolsBridge& m_bridge;
    ProductTools m_products;
    EconomyTools m_economy;
    CustomerTools m_customers;
    EventTools m_events;
    MaintenanceTools m_maintenance;
    BuildingTools m_building;
    FeatureTools m_features{m_building};
    WorldTools m_world;
    CarWashTools m_car_wash;
    GarageTools m_garage{m_products};
    LotteryTools m_lottery{m_building};
    ChallengeTools m_challenges;
    MailTools m_mail;
    CheatTools m_cheats;
    KeyItemTools m_key_items;
    WorkerTools m_workers;
    SaveTools m_saves;
    std::array<ToolSet*, 17> m_sets{&m_economy,    &m_products, &m_key_items, &m_building,    &m_features, &m_lottery,
                                    &m_customers,  &m_workers,  &m_events,    &m_maintenance, &m_car_wash, &m_garage,
                                    &m_challenges, &m_mail,     &m_cheats,    &m_world,       &m_saves};
    SingletonCache m_singletons;
    core::ToolLog m_log;
    core::Every m_publish{1.0};
    bool m_was_client{};
};

} // namespace gsscoop::game
