#pragma once
// The items this machine moves: the one in the local player's hands, and ones it dropped or threw
// until they lie still. Each keeps the phase the host last heard, so ItemShare reports only changes.
// Game thread only.
#include "ItemActors.h"
#include "core/protocol/Protocol.h"
#include "core/sync/ItemMotion.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class HookRegistry;

struct OwnedItem
{
    RC::Unreal::FWeakObjectPtr actor;
    core::NetId id{core::k_no_entity};  // none while a client waits for the host's id
    std::uint32_t token{};              // a client's number for it in ItemAnnounce
    std::string item_class;
    core::ItemPhase phase{core::ItemPhase::Held};
    std::optional<core::ItemPhase> reported;  // what the host knows
    bool gone{};
    bool done{};       // the host has heard it is gone or lies still; prune drops it
    bool confirmed{};  // the host has named this machine its owner, so a later owner means someone took it
    bool from_world{};  // it lay at origin before it was picked up
    core::Vec3 origin;
    core::Pose pose;
    core::RestDetector rest;
    core::PoseGate gate;
};

class HeldItems
{
  public:
    void install(HookRegistry& hooks);
    void start();
    void stop();

    // Reads the local player's hands and every owned item. id_of names the shared item an actor is.
    void poll(RC::Unreal::UObject* pawn, double now, const std::function<core::NetId(RC::Unreal::UObject*)>& id_of);

    std::vector<OwnedItem>& owned() { return m_owned; }
    OwnedItem* find(core::NetId id);
    OwnedItem* find_token(std::uint32_t token);
    // Someone else owns it now: stop moving it, and take it out of the local player's hands if it is there.
    void give_up(core::NetId id, RC::Unreal::UObject* pawn);
    // give_up for an item being iterated: marks it done without pruning.
    void drop(OwnedItem& item, RC::Unreal::UObject* pawn);
    // The host takes over a leaving player's item: it falls by physics here until it lies still.
    void adopt(core::NetId id, RC::Unreal::UObject* actor, double now);
    // Drops the items marked done.
    void prune();
    // The actor is one this machine moves, or in the local player's hands.
    bool moves(RC::Unreal::UObject* actor) const;

    ItemActors& actors() { return m_actors; }

  private:
    void picked(RC::Unreal::UObject* actor, const std::function<core::NetId(RC::Unreal::UObject*)>& id_of);
    void released(RC::Unreal::UObject* actor, double now);

    ItemActors m_actors;
    std::vector<OwnedItem> m_owned;
    RC::Unreal::FWeakObjectPtr m_hand;
    bool m_holding{};
    // Where the last product the local player clicked was lying, read before the click runs.
    RC::Unreal::FWeakObjectPtr m_clicked;
    core::Vec3 m_clicked_at;
    bool m_running{};
};

} // namespace gsscoop::game
