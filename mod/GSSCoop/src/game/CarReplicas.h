#pragma once
// Client copies of the host's customer cars: spawned from CustomerSpawn without AI or physics, moved
// from AiTransforms, destroyed on CustomerGone. Game thread only.
#include "core/Interpolator.h"
#include "core/Protocol.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <map>
#include <set>
#include <string>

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
    void add(core::NetId id, const std::string& vehicle_class, const core::Vec3& pos, const core::Rot3& rot);
    void remove(core::NetId id);
    void push(const core::AiTransformsMsg& msg, double now);
    void update(RC::Unreal::UWorld* world, double now);
    void clear();

    std::size_t count() const { return m_cars.size(); }

  private:
    struct Car
    {
        std::string vehicle_class;
        core::Pose start;
        core::Interpolator interp;
        RC::Unreal::FWeakObjectPtr actor;
        double next_spawn{};
    };

    RC::Unreal::UObject* spawn(RC::Unreal::UWorld* world, core::NetId id, const Car& car, const core::Pose& pose);
    RC::Unreal::UClass* load_class(const std::string& path);

    std::map<core::NetId, Car> m_cars;
    std::map<std::string, RC::Unreal::FWeakObjectPtr> m_classes;
    std::set<std::string> m_failed_classes;
};

} // namespace gsscoop::game
