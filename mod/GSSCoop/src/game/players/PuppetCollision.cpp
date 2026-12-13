#include "PuppetCollision.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <cmath>
#include <cstdint>
#include <string_view>
#include <Unreal/AActor.hpp>
#include <Unreal/UClass.hpp>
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
constexpr float k_fit_tolerance = 0.5f; // cm

UObject* capsule_of(UObject* actor)
{
    return field_object(actor, STR("CapsuleComponent"));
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

// The mesh, body parts, hat, shadow caster and widgets all go: the game's interaction traces look for
// object types, not channels, so a part left colliding could still be found under the cursor.
bool others_off(UObject* actor, UObject* capsule)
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
        if (component && component != capsule && !component->IsUnreachable() &&
            !set_collision(component, k_no_collision))
        {
            return false;
        }
    }
    return true;
}

// Pawn is not among the player's trace object types, and no trigger hears a capsule without overlap events.
bool pawns_only(UObject* capsule)
{
    FunctionCall block(capsule, STR("SetCollisionResponseToChannel"));
    FunctionCall overlaps(capsule, STR("SetGenerateOverlapEvents"));
    return set_collision(capsule, k_no_collision) &&
           call_byte(capsule, STR("SetCollisionObjectType"), "Channel", k_pawn) &&
           call_byte(capsule, STR("SetCollisionResponseToAllChannels"), "NewResponse", k_ignore) &&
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

bool PuppetCollision::setup(UObject* puppet)
{
    *this = PuppetCollision{};
    auto* actor = static_cast<RC::Unreal::AActor*>(puppet);
    actor->SetActorEnableCollision(false);
    UObject* capsule = capsule_of(puppet);
    if (!capsule || !others_off(puppet, capsule) || !pawns_only(capsule))
    {
        return false;
    }
    m_radius = read_float(capsule, STR("GetScaledCapsuleRadius"));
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
    if (player && !m_fitted)
    {
        // The NPC body's capsule may be wider or narrower than a player's.
        m_fitted = true;
        FunctionCall fit(capsule_of(puppet), STR("SetCapsuleRadius"));
        if (std::abs(player->radius - m_radius) > k_fit_tolerance && fit.set<float>("Radius", player->radius) &&
            fit.set<bool>("bUpdateOverlaps", false) && fit.invoke())
        {
            m_radius = player->radius;
        }
    }
    bool on = true;
    if (player && half_height > 0.f)
    {
        on = core::puppet_blocks(m_blocking, core::capsule_overlap({centre, m_radius, half_height}, *player));
    }
    return set_blocking(puppet, on);
}

void PuppetCollision::off(UObject* puppet)
{
    set_blocking(puppet, false);
}

bool PuppetCollision::set_blocking(UObject* puppet, bool on)
{
    if (!m_ready || on == m_blocking || !set_collision(capsule_of(puppet), on ? k_query_only : k_no_collision))
    {
        return false;
    }
    m_blocking = on;
    return true;
}

} // namespace gsscoop::game
