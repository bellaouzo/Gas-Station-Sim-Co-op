#include "QueueArrows.h"

#include "core/Rotation.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"

#include <cstdint>
#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// FSavedWayPoint (GSS2.hpp), 0x50. The AI path is left empty: no customer stands at a new point.
struct alignas(16) RawSavedWayPoint
{
    RawTransform transform;
    void* ai_path_data{};
    std::int32_t ai_path_num{};
    std::int32_t ai_path_max{};
    std::int32_t position{};
    std::uint8_t pad[12]{};
};
static_assert(sizeof(RawSavedWayPoint) == 0x50);

// FWayPoint (GSS2.hpp): the customer standing there, then the arrow.
constexpr std::size_t k_arrow = 0x8;
const ArrayLayout k_waypoints{L"Waypoints", 0x10, {{L"AICharacterBase", 0x0, 8}, {L"ArrowComponent", k_arrow, 8}}};

const LayoutTable k_layout{"register queue points changed with the hammer",
                           {{L"/Script/GSS2.InteractableActor", {&k_waypoints}}}};

UObject* arrow_at(const RawArray& a, std::int32_t i)
{
    UObject* arrow = *reinterpret_cast<UObject**>(k_waypoints.entry(a, i) + k_arrow);
    return arrow && !arrow->HasAnyInternalFlags(EInternalObjectFlags::PendingKill) ? arrow : nullptr;
}

template <class T> std::optional<T> read_component(UObject* component, const wchar_t* function)
{
    FunctionCall call(component, function);
    return call.invoke() ? call.get<T>("ReturnValue") : std::nullopt;
}

bool move_arrow(UObject* arrow, const core::QueuePoint& point)
{
    FunctionCall move(arrow, STR("K2_SetWorldLocationAndRotation"));
    return move.set<core::Vec3>("NewLocation", point.pos) && move.set<core::Rot3>("NewRotation", point.rot) &&
           move.set<bool>("bSweep", false) && move.set<bool>("bTeleport", true) && move.invoke();
}

bool add_arrow(UObject* cash_desk, const core::QueuePoint& point, std::int32_t position)
{
    RawSavedWayPoint saved;
    const core::Quat q = core::quat_of(point.rot);
    saved.transform.rotation[0] = q.x;
    saved.transform.rotation[1] = q.y;
    saved.transform.rotation[2] = q.z;
    saved.transform.rotation[3] = q.w;
    saved.transform.translation[0] = point.pos.x;
    saved.transform.translation[1] = point.pos.y;
    saved.transform.translation[2] = point.pos.z;
    saved.position = position;
    FunctionCall load(cash_desk, STR("LoadQueuePoint"));
    return load.set<RawSavedWayPoint>("WayPoint", saved) && load.invoke();
}

bool destroy_arrow(UObject* cash_desk, UObject* arrow)
{
    FunctionCall destroy(arrow, STR("K2_DestroyComponent"));
    return destroy.set<UObject*>("Object", cash_desk) && destroy.invoke();
}

} // namespace

bool check_queue_layout(std::string_view system)
{
    return check_layout(system, k_layout);
}

std::optional<std::vector<core::QueuePoint>> read_queue(UObject* cash_desk)
{
    const RawArray* a = k_waypoints.array(cash_desk);
    if (!a || a->num < 0 || static_cast<std::size_t>(a->num) > core::k_max_queue_points)
    {
        return std::nullopt;
    }
    std::vector<core::QueuePoint> out;
    for (std::int32_t i = 0; i < a->num; ++i)
    {
        UObject* arrow = arrow_at(*a, i);
        const auto pos = arrow ? read_component<core::Vec3>(arrow, STR("K2_GetComponentLocation")) : std::nullopt;
        const auto rot = arrow ? read_component<core::Rot3>(arrow, STR("K2_GetComponentRotation")) : std::nullopt;
        if (!pos || !rot)
        {
            return std::nullopt;
        }
        out.push_back(core::QueuePoint{*pos, *rot});
    }
    return out;
}

bool write_queue(UObject* cash_desk, const std::vector<core::QueuePoint>& points, std::string& why)
{
    RawArray* a = k_waypoints.array(cash_desk);
    if (!a || a->num < 0)
    {
        why = "no Waypoints";
        return false;
    }
    const auto want = static_cast<std::int32_t>(points.size());
    const std::int32_t have = a->num;
    for (std::int32_t i = 0; i < have && i < want; ++i)
    {
        UObject* arrow = arrow_at(*a, i);
        if (!arrow || !move_arrow(arrow, points[static_cast<std::size_t>(i)]))
        {
            why = std::format("could not move queue point {}", i);
            return false;
        }
    }
    for (std::int32_t i = have; i < want; ++i)
    {
        if (!add_arrow(cash_desk, points[static_cast<std::size_t>(i)], i))
        {
            why = std::format("could not add queue point {}", i);
            return false;
        }
    }
    if (have > want)
    {
        for (std::int32_t i = want; i < have; ++i)
        {
            if (UObject* arrow = arrow_at(*a, i))
            {
                destroy_arrow(cash_desk, arrow);
            }
        }
        a->num = want; // FWayPoint holds two pointers, nothing to destruct
    }
    FunctionCall count(cash_desk, STR("CountQueuePoints"));
    count.invoke();
    return true;
}

} // namespace gsscoop::game
