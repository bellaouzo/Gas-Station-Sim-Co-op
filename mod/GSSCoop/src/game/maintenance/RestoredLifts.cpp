#include "RestoredLifts.h"

#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "GarageParts.h"

#include <format>
#include <optional>
#include <set>
#include <Unreal/UObject.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "garage";

UObject** raised_by(UObject* lift)
{
    return lift->GetValuePtrByPropertyNameInChain<UObject*>(STR("Instaginator"));
}

// A garage worker raises its lift itself and ends the job with its own StartCarLift.
std::set<UObject*> worker_lifts()
{
    std::vector<UObject*> tasks;
    find_all_of(STR("Employee_Garage_C"), tasks);
    std::set<UObject*> out;
    for (UObject* task : tasks)
    {
        if (UObject* lift = actor_field(task, L"CarLift"))
        {
            out.insert(lift);
        }
    }
    return out;
}

bool stranded(UObject* lift, UObject* car)
{
    UObject** by = raised_by(lift);
    return car && by && !*by && lift_up(lift).value_or(false) &&
           !read_bool_property(car, L"bVehicleWasFixed").value_or(true);
}

// A load can run the customer's LoadLift before the lift is marked up, and then nothing is bound to the car's
// parts. LoadLift again binds them and raises the lift; UpdateVehiclePart is the lift's own check after a fix,
// which ends the job through StartCarLift once no part is broken.
bool pick_up(UObject* lift, UObject* car, UObject* pawn)
{
    *raised_by(lift) = pawn;
    FunctionCall load(lift, STR("LoadLift"));
    if (!load.invoke())
    {
        return false;
    }
    FunctionCall recheck(lift, STR("UpdateVehiclePart"));
    return recheck.set<UObject*>("TargetActor", car) && recheck.set<bool>("Fixed", true) && recheck.invoke();
}

} // namespace

void RestoredLifts::update(const EntityRegistry& entities, UObject* pawn, double now)
{
    if (!pawn || !is_a(pawn, L"GSSPlayerCharacter"))
    {
        return;
    }
    std::optional<std::set<UObject*>> workers;
    std::vector<core::LiftSeen> seen;
    for (UObject* lift : car_lifts())
    {
        const core::NetId id = entities.id_of(lift);
        if (id == core::k_no_entity)
        {
            continue;
        }
        UObject* car = lift_car(lift);
        bool stuck = stranded(lift, car);
        if (stuck)
        {
            if (!workers)
            {
                workers = worker_lifts();
            }
            stuck = !workers->contains(lift);
        }
        seen.push_back(core::LiftSeen{id, car ? entities.id_of(car) : core::k_no_entity, stuck});
    }
    for (const core::NetId id : m_restore.due(seen, now))
    {
        UObject* lift = entities.actor(id);
        UObject* car = lift ? lift_car(lift) : nullptr;
        if (!car)
        {
            continue;
        }
        const core::NetId car_id = entities.id_of(car);
        const std::size_t left = broken_parts(car).size();
        log_info(k_system, std::format("lift {} came up from the save with car {} on it ({} part(s) to repair) "
                                       "and nobody who raised it, so its last fix wouldn't end the job; it is the "
                                       "host's player's job now",
                                       id, car_id, left));
        if (!pick_up(lift, car, pawn))
        {
            log_warn(k_system, std::format("lift {}: LoadLift or UpdateVehiclePart failed; press its button to end "
                                           "the job",
                                           id));
            continue;
        }
        if (left == 0)
        {
            const bool ended = !lift_up(lift).value_or(true);
            ended ? log_info(k_system,
                             std::format("lift {}: every part of car {} was fixed, so its job ended", id, car_id))
                  : log_warn(k_system, std::format("lift {}: every part of car {} is fixed but the job did not end; "
                                                   "press its button to end it",
                                                   id, car_id));
        }
    }
}

} // namespace gsscoop::game
