#include "LookTrace.h"

#include "core/sync/Markers.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/RawTypes.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FWeakObjectPtr.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "players";

// FHitResult in UE 4.27 (Engine.hpp in the header dump).
struct RawHit
{
    std::uint8_t bytes[0x88];
};
constexpr std::size_t k_hit_distance = 0x08;
constexpr std::size_t k_hit_impact_point = 0x18;
constexpr std::size_t k_hit_actor = 0x68;
static_assert(sizeof(FWeakObjectPtr) == 8);

constexpr std::uint8_t k_no_debug_draw = 0;

bool g_warned{};

void warn_once(const char* what)
{
    if (!std::exchange(g_warned, true))
    {
        log_warn(k_system, std::format("markers can't see what the player looks at: {}", what));
    }
}

struct View
{
    core::Vec3 pos;
    core::Rot3 rot;
};

std::optional<View> camera_view(UObject* controller)
{
    UObject* manager = actor_field(controller, STR("PlayerCameraManager"));
    FunctionCall where(manager, STR("GetCameraLocation"));
    FunctionCall turn(manager, STR("GetCameraRotation"));
    if (!manager || !where.invoke() || !turn.invoke())
    {
        return std::nullopt;
    }
    const auto pos = where.get<core::Vec3>("ReturnValue");
    const auto rot = turn.get<core::Rot3>("ReturnValue");
    if (!pos || !rot)
    {
        return std::nullopt;
    }
    return View{*pos, *rot};
}

} // namespace

std::optional<LookHit> look_trace(UObject* controller, UObject* pawn, float reach, LookChannel channel)
{
    const auto view = camera_view(controller);
    if (!view)
    {
        warn_once("no camera manager with GetCameraLocation and GetCameraRotation");
        return std::nullopt;
    }
    static UObject* library = find_object_as<UObject>(STR("/Script/Engine.Default__KismetSystemLibrary"));
    FunctionCall trace(library, STR("LineTraceSingle"));
    // The held item sits in front of the camera, and while driving the vehicle is the controller's pawn.
    std::array<UObject*, 2> ignore{};
    std::int32_t ignored = 0;
    for (UObject* actor : {actor_field(pawn, STR("HandleActor")), actor_field(controller, STR("Pawn"))})
    {
        if (actor && actor != pawn)
        {
            ignore[static_cast<std::size_t>(ignored++)] = actor;
        }
    }
    const RawArray ignore_list{reinterpret_cast<std::uint8_t*>(ignore.data()), ignored, 2};
    const core::Vec3 end = core::look_end(view->pos, view->rot, reach);
    if (!library || !trace.set<UObject*>("WorldContextObject", pawn) || !trace.set<core::Vec3>("Start", view->pos) ||
        !trace.set<core::Vec3>("End", end) ||
        !trace.set<std::uint8_t>("TraceChannel", static_cast<std::uint8_t>(channel)) ||
        !trace.set<bool>("bTraceComplex", false) || !trace.set<RawArray>("ActorsToIgnore", ignore_list) ||
        !trace.set<std::uint8_t>("DrawDebugType", k_no_debug_draw) || !trace.set<bool>("bIgnoreSelf", true) ||
        !trace.invoke())
    {
        warn_once("KismetSystemLibrary:LineTraceSingle didn't take its parameters");
        return std::nullopt;
    }
    const auto hit = trace.get<RawHit>("OutHit");
    if (!trace.get<bool>("ReturnValue").value_or(false) || !hit)
    {
        return std::nullopt;
    }
    LookHit out;
    std::memcpy(&out.pos, hit->bytes + k_hit_impact_point, sizeof(out.pos));
    std::memcpy(&out.distance, hit->bytes + k_hit_distance, sizeof(out.distance));
    FWeakObjectPtr actor;
    std::memcpy(static_cast<void*>(&actor), hit->bytes + k_hit_actor, sizeof(actor));
    out.actor = actor.Get();
    return out;
}

bool cursor_shown(UObject* controller)
{
    return read_bool_property(controller, STR("bShowMouseCursor")).value_or(false);
}

std::vector<std::string> class_chain(UObject* obj)
{
    std::vector<std::string> names;
    for (UClass* c = obj ? obj->GetClassPrivate() : nullptr; c; c = c->GetSuperClass())
    {
        names.push_back(narrow(c->GetName()));
    }
    return names;
}

UObject* attach_parent(UObject* actor)
{
    FunctionCall parent(actor, STR("GetAttachParentActor"));
    return parent.invoke() ? parent.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
}

} // namespace gsscoop::game
