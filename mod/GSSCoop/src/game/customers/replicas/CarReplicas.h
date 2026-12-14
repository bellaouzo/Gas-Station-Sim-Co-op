#pragma once
// Client copies of the host's customer cars: spawned from CustomerSpawn without AI or physics, moved
// from AiTransforms, destroyed on CustomerGone. Game thread only.
#include "core/protocol/CustomerMessages.h"
#include "core/sync/Interpolator.h"
#include "core/sync/SettleBlend.h"
#include "game/engine/ReplicaSpawn.h"

#include <map>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UClass;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

// Turns physics and the vehicle movement off again, after a game call that may have turned them on.
void make_car_inert(RC::Unreal::UObject* car);

class CarReplicas
{
  public:
    // The car of a host customer; does nothing for a customer on foot or a car already shown.
    void add(const core::CustomerSpawnMsg& spawn);
    void remove(core::NetId id);
    void push(const core::AiTransformsMsg& msg, double now);
    // Places each car at its pose at once: the host's game jumped it there.
    void snap(const core::AiSnapMsg& msg, double now);
    // Spawns at most spawn_budget missing cars and takes what it used off it.
    void update(RC::Unreal::UWorld* world, double now, int& spawn_budget);
    void clear();

    std::size_t count() const { return m_cars.size(); }
    RC::Unreal::UObject* actor(core::NetId id) const;
    // shown or waiting to be
    bool has(core::NetId id) const { return m_cars.contains(id); }
    // After a game call that may have moved the replica (a wash station's PutInCar), so the move never shows.
    void put_back(core::NetId id);

  private:
    struct Car
    {
        std::string vehicle_class;
        std::vector<core::PaintColor> paint_colors;
        std::vector<core::PaintScalar> paint_scalars;
        std::uint8_t setup{};
        core::Pose start;
        core::Interpolator interp;
        core::SettleBlend settle;
        RC::Unreal::FWeakObjectPtr actor;
        ActorPlacement placement;
        double next_spawn{};
        bool shown{};
        bool lost_logged{};
        bool jump_logged{};
        bool moved_logged{};
    };

    // Puts the replica back where it was placed if this game moved it.
    void keep_in_place(core::NetId id, Car& car, RC::Unreal::UObject* actor);
    RC::Unreal::UObject* spawn(RC::Unreal::UWorld* world, core::NetId id, const Car& car, const core::Pose& pose);

    std::map<core::NetId, Car> m_cars;
    ReplicaSpawner m_spawner;
};

} // namespace gsscoop::game
