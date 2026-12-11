#pragma once
// The "+$" popup a paying customer brings up (NPC_MONEY_WIDGET_C, made by the host's Task Result), shown on
// the clients too, since their games never run the payment. Game thread only.
#include "core/protocol/MoneyMessages.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/SyncSystem.h"

#include <cstddef>
#include <string>
#include <vector>

namespace gsscoop::game
{

class HookCall;

class MoneyPopups final : public SyncSystem
{
  public:
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void stop() override;
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* local_pawn, double now) override;
    void tick(SyncContext& ctx) override;
    std::string dump() const override;

  private:
    static constexpr std::size_t k_max_queued = 8;

    void on_shown(HookCall& call);               // host
    bool show(const core::MoneyPopupMsg& popup); // client

    ReplicaSpawner m_classes;                    // loads the widget and task classes
    std::vector<core::MoneyPopupMsg> m_outgoing; // host
    std::vector<core::MoneyPopupMsg> m_incoming; // client, shown on the next frame
    std::size_t m_shown{};
    bool m_logged_failure{};
};

} // namespace gsscoop::game
