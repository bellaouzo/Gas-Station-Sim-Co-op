#pragma once
// Client: the host's customers and their cars, shown in place of this game's own. Game thread only.
#include "CarReplicas.h"
#include "core/Every.h"
#include "core/protocol/CustomerMessages.h"
#include "WalkerReplicas.h"

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class CustomerReplicas
{
  public:
    void add(const core::CustomerSpawnMsg& spawn);
    void remove(core::NetId id);
    void clear();

    void push(const core::AiTransformsMsg& msg, double now);
    void snap(const core::AiSnapMsg& msg, double now) { m_cars.snap(msg, now); }
    void play(const core::CustomerAnimMsg& anim);
    void play_montage(const core::CustomerMontageMsg& montage);
    // Also removes this game's own customers, which would stand under the replicas: every second at
    // first, since a client that joins as its world finishes loading gets the save's customers only
    // after that, then every 10 seconds. viewer is the local player's pawn: replicas far from it are moved
    // on fewer frames.
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* viewer, double now);

    RC::Unreal::UObject* actor(core::NetId id) const { return m_walkers.actor(id); }
    core::NetId id_of(RC::Unreal::UObject* actor) const { return m_walkers.id_of(actor); }
    RC::Unreal::UObject* car(core::NetId vehicle) const { return m_cars.actor(vehicle); }
    bool has_car(core::NetId vehicle) const { return m_cars.has(vehicle); }
    void put_back_car(core::NetId vehicle) { m_cars.put_back(vehicle); }

  private:
    CarReplicas m_cars;
    WalkerReplicas m_walkers;
    double m_started{-1.0};
    double m_last_update{-1.0};
    core::Every m_fast_sweep{1.0};
    core::Every m_slow_sweep{10.0};
    int m_removed{};
};

} // namespace gsscoop::game
