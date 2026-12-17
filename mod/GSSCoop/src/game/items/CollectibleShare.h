#pragma once
// Collectible cards placed in the level (docs/systems/collectibles.md). A card is one object in the shared
// world: whoever picks it up first keeps it, and it goes on every machine. The host's world keeps the list
// (CollectibleItemsManager.RemovedCards, saved with its game); a client's click asks the host first. The PC
// card shop (CardShop) runs alongside, since its cards go into the same player records.
// Game thread only.
#include "CardShop.h"
#include "core/Every.h"
#include "core/protocol/TrunkMessages.h"
#include "core/session/Actions.h"
#include "core/sync/CollectibleSync.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/players/LocalPlayer.h"
#include "game/SyncSystem.h"

#include <cstddef>
#include <map>
#include <set>
#include <span>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{

class HookCall;
class Notices;
class PlayerActions;

class CollectibleShare final : public SyncSystem
{
  public:
    CollectibleShare(PlayerActions& actions, Notices& notices)
        : m_actions(actions), m_notices(notices), m_shop(actions, notices)
    {
    }

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

    // Host: the cards clients picked up or bought since the last call, for their player records.
    std::vector<std::pair<core::PlayerId, std::vector<core::TrunkItem>>> take_card_grants();

  private:
    struct Click
    {
        core::CollectibleTake take;
        bool replay{}; // its pickup was skipped here and runs once the host agrees
    };
    struct Answer
    {
        Click click;
        core::ActionStatus status{};
        core::CardRefusal why{};
    };

    bool on_click(HookCall& call); // client
    void send(SyncContext& ctx);   // client
    void finish(const Answer& answer);
    void pick_up_here(const Click& click);
    void on_list(const core::CollectiblesTakenMsg& msg);                                // client
    core::ActionReply on_take(core::PlayerId from, std::span<const std::uint8_t> args); // host
    void scan();
    void poll_removed(); // this world's RemovedCards
    void poll_host(const std::vector<std::string>& removed, bool first);
    void apply(); // client: the host's list onto this world
    bool remove_here(const std::string& card);

    PlayerActions& m_actions;
    Notices& m_notices;
    CardShop m_shop;
    core::CollectibleSync m_sync;
    std::map<std::string, std::string> m_cards;                                         // lying here: path, class
    std::vector<Click> m_clicks;                                                        // client: to send
    std::vector<Answer> m_answers;                                                      // client: to finish in tick
    std::vector<std::pair<core::PlayerId, std::vector<core::TrunkItem>>> m_card_grants; // host
    std::set<std::string> m_noted; // client: added to its RemovedCards
    std::set<std::string> m_seen;  // client: in its RemovedCards when last read
    RC::Unreal::FWeakObjectPtr m_manager;
    ReplicaSpawner m_card_classes;
    LocalPlayer m_local;
    core::Every m_scan{5.0};
    core::Every m_poll{1.0};
    core::Every m_reapply{10.0}; // client
    double m_now{};
    bool m_active{};
    bool m_dirty{};      // host: the list changed since it was sent
    bool m_apply{};      // client: the taken list or this world changed since apply() ran
    bool m_had_list{};   // client: the first list is the join's, with no toast
    bool m_read_world{}; // this world's RemovedCards were read once
    bool m_replaying{};
    std::size_t m_from_clients{}; // host
    std::size_t m_removed{};
};

} // namespace gsscoop::game
