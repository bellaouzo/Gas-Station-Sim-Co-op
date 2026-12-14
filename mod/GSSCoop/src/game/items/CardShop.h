#pragma once
// The PC card shop (docs/systems/collectibles.md, "Card shop"). A client's Buy is held and sent to the host,
// which pays from the shared wallet and keeps the cards in that player's record; the client's player then
// gets the cards as the game's own purchase gives them. The host's own purchases run as in the game.
// Game thread only.
#include "core/protocol/TrunkMessages.h"
#include "core/session/Actions.h"
#include "core/sync/CardShopSync.h"
#include "game/economy/Wallet.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/players/LocalPlayer.h"
#include "game/SyncSystem.h"

#include <cstddef>
#include <map>
#include <optional>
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

class CardShop
{
  public:
    CardShop(PlayerActions& actions, Notices& notices) : m_actions(actions), m_notices(notices) {}

    void install(HookRegistry& hooks);
    void start(core::Role role, double now);
    void stop();
    // active: a host, or a client in a session
    void tick(SyncContext& ctx, bool active);
    std::string dump() const;

    // Host: the cards clients bought since the last call, for their player records.
    std::vector<std::pair<core::PlayerId, std::vector<core::TrunkItem>>> take_grants()
    {
        return std::exchange(m_grants, {});
    }

  private:
    struct Answer
    {
        core::CardOrder order;
        core::ActionStatus status{};
        core::CardOrderRefusal why{};
    };

    bool on_buy(HookCall& call); // client
    void send(SyncContext& ctx); // client
    void finish(const Answer& answer);
    void give_here(const core::CardOrder& order);
    void take_from_basket(const std::vector<std::string>& cards);
    void on_applied(const core::ActionAppliedMsg& applied);                              // client
    core::ActionReply on_order(core::PlayerId from, std::span<const std::uint8_t> args); // host
    std::optional<float> price_of(const std::string& card_class);                        // host
    bool pay(std::int32_t charge, std::size_t cards);                                    // host

    PlayerActions& m_actions;
    Notices& m_notices;
    core::Role m_role{core::Role::Host};
    std::optional<core::CardOrder> m_to_send;                                      // client
    std::vector<Answer> m_answers;                                                 // client: to finish in tick
    std::vector<std::pair<core::PlayerId, std::vector<core::TrunkItem>>> m_grants; // host
    std::map<std::string, std::optional<float>> m_prices;                          // host: by card class
    core::CardOrderWait m_wait;
    RC::Unreal::FWeakObjectPtr m_order_list; // client: the basket the order came from
    Wallet m_wallet;
    ReplicaSpawner m_classes;
    LocalPlayer m_local;
    double m_now{};
    core::PlayerId m_me{core::k_no_player};
    bool m_running{};
    bool m_active{};
    std::size_t m_bought{}; // cards, by this player (client) or by clients (host)
};

} // namespace gsscoop::game
