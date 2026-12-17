#include "PuppetCollision.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <cstdint>
#include <string_view>
#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::UClass;
using RC::Unreal::UObject;

// ECollisionEnabled
constexpr std::uint8_t k_no_collision = 0;
constexpr std::uint8_t k_query_only = 1; // no physics, so nothing simulated is ever pushed
// ECollisionChannel, ECollisionResponse
constexpr std::uint8_t k_pawn = 2;
constexpr std::uint8_t k_ignore = 0;
constexpr std::uint8_t k_block = 2;
constexpr std::uint8_t k_no_step_up = 0; // ECanBeCharacterBase::ECB_No

const Prop<std::uint8_t> k_step_up_on{L"CanCharacterStepUpOn"};
const LayoutTable k_layout{"puppet collision", {{L"/Script/Engine.PrimitiveComponent", {&k_step_up_on}}}};

// About the torso's half width; the capsule fallback takes it, and the lag check uses it for the mesh too.
constexpr float k_body_radius = 22.f;

UObject* capsule_of(UObject* actor)
{
    return field_object(actor, STR("CapsuleComponent"));
}

// The character mesh, if its skeletal mesh has a physics asset to collide with.
UObject* mesh_with_bodies(UObject* actor)
{
    UObject* mesh = field_object(actor, STR("Mesh"));
    UObject* skeletal = mesh ? field_object(mesh, STR("SkeletalMesh")) : nullptr;
    return skeletal && field_object(skeletal, STR("PhysicsAsset")) ? mesh : nullptr;
}

UObject* body_of(UObject* actor, bool on_mesh)
{
    return on_mesh ? field_object(actor, STR("Mesh")) : capsule_of(actor);
}

// Without this the player's movement steps up onto a low part of the body, like a foot.
void no_step_up(UObject* component)
{
    k_step_up_on.set(component, k_no_step_up);
}

bool call_byte(UObject* component, const wchar_t* function, std::string_view param, std::uint8_t value)
{
    FunctionCall call(component, function);
    return call.set<std::uint8_t>(param, value) && call.invoke();
}

bool set_collision(UObject* component, std::uint8_t type)
{
    return call_byte(component, STR("SetCollisionEnabled"), "NewType", type);
}

float read_float(UObject* component, const wchar_t* function)
{
    FunctionCall call(component, function);
    return call.invoke() ? call.get<float>("ReturnValue").value_or(0.f) : 0.f;
}

// Everything but the body goes: the game's interaction traces look for object types, not channels, so a part
// left colliding could still be found under the cursor.
bool others_off(UObject* actor, UObject* body)
{
    static UClass* primitive = find_object_as<UClass>(STR("/Script/Engine.PrimitiveComponent"));
    FunctionCall get(actor, STR("K2_GetComponentsByClass"));
    if (!primitive || !get.set<UObject*>("ComponentClass", primitive) || !get.invoke())
    {
        return false;
    }
    const RawArray found = get.get<RawArray>("ReturnValue").value_or(RawArray{});
    for (std::int32_t i = 0; found.data && i < found.num; ++i)
    {
        UObject* component = reinterpret_cast<UObject* const*>(found.data)[i];
        if (component && component != body && !component->IsUnreachable() && !set_collision(component, k_no_collision))
        {
            return false;
        }
    }
    return true;
}

// Pawn is not among the player's trace object types, and no trigger hears a capsule without overlap events.
bool pawns_only(UObject* body)
{
    FunctionCall block(body, STR("SetCollisionResponseToChannel"));
    FunctionCall overlaps(body, STR("SetGenerateOverlapEvents"));
    no_step_up(body);
    return set_collision(body, k_no_collision) && call_byte(body, STR("SetCollisionObjectType"), "Channel", k_pawn) &&
           call_byte(body, STR("SetCollisionResponseToAllChannels"), "NewResponse", k_ignore) &&
           block.set<std::uint8_t>("Channel", k_pawn) && block.set<std::uint8_t>("NewResponse", k_block) &&
           block.invoke() && overlaps.set<bool>("bInGenerateOverlapEvents", false) && overlaps.invoke();
}

} // namespace

std::optional<core::Capsule> pawn_capsule(UObject* pawn)
{
    UObject* capsule = capsule_of(pawn);
    if (!capsule)
    {
        return std::nullopt;
    }
    core::Capsule out{actor_location(pawn), read_float(capsule, STR("GetScaledCapsuleRadius")),
                      read_float(capsule, STR("GetScaledCapsuleHalfHeight"))};
    if (out.radius <= 0.f || out.half_height <= 0.f)
    {
        return std::nullopt;
    }
    return out;
}

bool PuppetCollision::check_layout(std::string_view system)
{
    return game::check_layout(system, k_layout);
}

bool PuppetCollision::setup(UObject* puppet)
{
    *this = PuppetCollision{};
    auto* actor = static_cast<RC::Unreal::AActor*>(puppet);
    actor->SetActorEnableCollision(false);
    UObject* body = mesh_with_bodies(puppet);
    m_on_mesh = body != nullptr;
    if (!body)
    {
        body = capsule_of(puppet);
        FunctionCall narrow(body, STR("SetCapsuleRadius"));
        if (!body || !narrow.set<float>("Radius", k_body_radius) || !narrow.set<bool>("bUpdateOverlaps", false) ||
            !narrow.invoke())
        {
            return false;
        }
    }
    if (!others_off(puppet, body) || !pawns_only(body))
    {
        return false;
    }
    actor->SetActorEnableCollision(true);
    m_ready = true;
    return true;
}

bool PuppetCollision::follow(UObject* puppet, const core::Vec3& centre, float half_height,
                             const std::optional<core::Capsule>& player)
{
    if (!m_ready)
    {
        return false;
    }
    bool on = true;
    if (player && half_height > 0.f)
    {
        on = core::puppet_blocks(m_blocking, core::capsule_overlap({centre, k_body_radius, half_height}, *player));
    }
    return set_blocking(puppet, on);
}

void PuppetCollision::off(UObject* puppet)
{
    set_blocking(puppet, false);
}

bool PuppetCollision::set_blocking(UObject* puppet, bool on)
{
    if (!m_ready || on == m_blocking || !set_collision(body_of(puppet, m_on_mesh), on ? k_query_only : k_no_collision))
    {
        return false;
    }
    m_blocking = on;
    return true;
}

} // namespace gsscoop::game
