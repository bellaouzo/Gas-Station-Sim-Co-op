#include "LiftScreens.h"

#include "core/protocol/GarageMessages.h"
#include "core/sync/GarageSync.h"
#include "game/customers/CustomerShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"

#include <cstdint>
#include <format>
#include <Unreal/UObject.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "garage";

struct Wanted
{
    bool up{};
    int broken{};
    UObject* car{};
};

// CarLift_BP_C:UpdateScreenTexts writes the number on both screens, as the lift's job does after each fix.
bool show_count(UObject* lift, int broken)
{
    FunctionCall call(lift, STR("UpdateScreenTexts"));
    return call.set<std::int32_t>("BrokenParts", broken) && call.invoke();
}

UObject* garage_hud(UObject* lift)
{
    auto** own = lift->GetValuePtrByPropertyNameInChain<UObject*>(STR("GameWidgetREF"));
    if (own && *own)
    {
        return *own;
    }
    std::vector<UObject*> garages;
    find_all_of(STR("Garage"), garages);
    for (UObject* garage : garages)
    {
        auto** slot =
            live_actor(garage) ? garage->GetValuePtrByPropertyNameInChain<UObject*>(STR("GameWidgetREF")) : nullptr;
        if (slot && *slot)
        {
            return *slot;
        }
    }
    return nullptr;
}

// What the host's lift does when its job ends (Garage.OnGarageGameFinishedEvent): the HUD drops the car
// and hides its repair counter.
bool end_job_view(UObject* lift, UObject* car)
{
    UObject* hud = garage_hud(lift);
    if (!hud)
    {
        return false;
    }
    FunctionCall call(hud, STR("OnGarageGameFinishs"));
    return call.set<UObject*>("CarLiftReference", lift) && call.set<UObject*>("CarReference", car) && call.invoke();
}

int broken_count(const core::Bytes& parts)
{
    int n = 0;
    for (const std::uint8_t p : parts)
    {
        n += (p & core::k_part_broken) ? 1 : 0;
    }
    return n;
}

} // namespace

void LiftScreens::update(const EntityRegistry& entities, const core::GarageClient& cars, const CustomerShare& customers)
{
    std::map<core::NetId, Wanted> wanted;
    for (const core::NetId id : cars.vehicles())
    {
        const core::GarageCar* car = cars.host(id);
        if (car && (car->flags & core::k_garage_on_lift))
        {
            wanted[car->lift] = Wanted{(car->flags & core::k_garage_lifted) != 0, broken_count(car->parts),
                                       customers.replica_vehicle(id)};
        }
    }
    for (const auto& [id, lift] : m_lifts)
    {
        wanted.try_emplace(id);
    }
    for (const auto& [id, want] : wanted)
    {
        UObject* lift = entities.actor(id);
        if (!lift || !live_actor(lift))
        {
            m_lifts.erase(id);
            continue;
        }
        Lift& state = m_lifts[id];
        if (state.up && !want.up)
        {
            UObject* car = state.car.Get();
            if (car && end_job_view(lift, car))
            {
                log_info(k_system,
                         std::format("host lift {} came down: the job is over, its HUD view closed here", id));
            }
        }
        const int count = want.up ? want.broken : 0;
        if ((want.up || state.shown >= 0) && state.shown != count)
        {
            if (show_count(lift, count))
            {
                log_verbose(k_system, std::format("lift {}: its screens show {} part(s) to repair", id, count));
                state.shown = count;
            }
            else if (state.shown != -2)
            {
                log_warn(k_system, std::format("lift {}: UpdateScreenTexts failed; its screens stay as they are", id));
                state.shown = -2;
            }
        }
        state.up = want.up;
        state.car = FWeakObjectPtr(want.car ? want.car : state.car.Get());
    }
    std::erase_if(m_lifts, [](const auto& e) { return !e.second.up && e.second.shown <= 0; });
}

} // namespace gsscoop::game
