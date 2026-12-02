#pragma once
// Client copies of the host's customer cars: spawned from CustomerSpawn without AI or physics, moved
// from AiTransforms, destroyed on CustomerGone. Game thread only.
#include "core/Interpolator.h"
#include "core/Protocol.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <map>
#include <set>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UClass;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class CarReplicas
{
  public:
    // The car of a host customer; does nothing for a customer on foot or a car already shown.
    void add(const core::CustomerSpawnMsg& spawn);
    void remove(core::NetId id);
    void push(const core::AiTransformsMsg& msg, double now);
    void update(RC::Unreal::UWorld* world, double now);
    void clear();

    std::size_t count() const { return m_cars.size(); }

  private:
    struct Car
    {
        std::string vehicle_class;
        std::vector<core::PaintColor> paint_colors;
        std::vector<core::PaintScalar> paint_scalars;
        core::Pose start;
        core::Interpolator interp;
        RC::Unreal::FWeakObjectPtr actor;
        double next_spawn{};
        bool shown{};
        bool lost_logged{};
    };

    RC::Unreal::UObject* spawn(RC::Unreal::UWorld* world, core::NetId id, const Car& car, const core::Pose& pose);
    RC::Unreal::UClass* load_class(const std::string& path);

    std::map<core::NetId, Car> m_cars;
    std::map<std::string, RC::Unreal::FWeakObjectPtr> m_classes;
    std::set<std::string> m_failed_classes;
};

} // namespace gsscoop::game
