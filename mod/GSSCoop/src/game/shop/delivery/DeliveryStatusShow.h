#pragma once
// Client: puts the host's delivery vehicles into this game's AIManager.ComingVehicles while they are queued
// or on their way, which is what the office PC's delivery status reads; a replica has no driver task for
// it to find. The client's spawn tick is skipped, so these entries never spawn anything. Anything else
// there for the trucks is taken out, since nothing on a client will send it (the painters' truck is
// left to PaintingOrders). Game thread only.
#include "core/sync/DeliveryStatus.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <array>
#include <cstdint>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class DeliveryStatusShow
{
  public:
    DeliveryStatusShow();

    // kinds: the core::k_coming_* bits to show
    void apply(RC::Unreal::UObject* game_state, std::uint8_t kinds);
    // Takes out the entries this put in.
    void clear(RC::Unreal::UObject* game_state);
    // Our entry for that core::k_coming_* bit is in the queue.
    bool showing(std::uint8_t bit) const;

  private:
    struct Kind
    {
        std::uint8_t bit{};
        std::string path;
        std::wstring name;
        std::string what;
        bool sweep{}; // other entries of this class are taken out
        bool shown{}; // our entry is in the queue
        bool taken{}; // something took our entry out; not put back until this delivery is over
    };

    RawArray* queue(RC::Unreal::UObject* game_state);
    void apply_kind(Kind& kind, RawArray& queue, bool want);
    void remove_stale(Kind& kind, RawArray& queue);

    std::array<Kind, core::k_delivery_vehicles.size()> m_kinds;
    ReplicaSpawner m_loader;
    RC::Unreal::FWeakObjectPtr m_ai_manager;
    bool m_told_unreadable{};
};

// Host: the core::k_coming_* bits of the delivery vehicles in its own ComingVehicles.
std::uint8_t queued_kinds(RC::Unreal::UObject* game_state);

} // namespace gsscoop::game
