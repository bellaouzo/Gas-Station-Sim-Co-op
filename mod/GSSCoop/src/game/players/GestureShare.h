#pragma once
// What players do with their hands, shown on their puppets (docs/systems/interaction.md, "Interaction
// animations"). Each machine watches its own player's hands and clicks and sends a PlayerGesture, which the
// host passes on; at a register or pump the puppet loops instead, from what CheckoutWatch already knows.
// Game thread only.
#include "core/protocol/PlayerMessages.h"
#include "core/sync/EntityTable.h"
#include "core/sync/Gestures.h"
#include "game/items/ItemActors.h"
#include "game/SyncSystem.h"
#include "PuppetGestures.h"

#include <set>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class CheckoutWatch;
class PuppetManager;

class GestureShare final : public SyncSystem
{
  public:
    GestureShare(const PuppetManager& puppets, const CheckoutWatch& watch) : m_anims(puppets), m_watch(watch) {}

    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;

    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_left(SyncContext& ctx, core::PlayerId id) override;
    std::string dump() const override;

  private:
    void on_gesture(SyncContext& ctx, core::PlayerId from, const core::PlayerGestureMsg& msg);
    void read_hands(RC::Unreal::UObject* pawn, double now);
    void forget_hands();
    void read_click(RC::Unreal::UObject* pawn, RC::Unreal::UObject* held, double now);
    void send_later(core::Gesture gesture, const std::string& what, double now);
    void hold_loops();

    PuppetGestures m_anims;
    const CheckoutWatch& m_watch;
    ItemActors m_items;
    core::HandWatch m_hands;
    core::GestureGate m_gate;
    RC::Unreal::FWeakObjectPtr m_last_held;
    std::string m_last_class;
    core::EntityHandle m_last_key{};
    bool m_hands_seen{}; // the hands were read once since the start, so what they held then isn't a pickup
    bool m_pressed{};
    std::vector<core::Gesture> m_out;
    std::set<core::PlayerId> m_looping;
    std::size_t m_sent{};
    std::size_t m_played{};
};

} // namespace gsscoop::game
