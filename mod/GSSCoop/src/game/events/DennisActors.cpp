#include "DennisActors.h"

#include "core/Types.h"
#include "game/customers/replicas/CustomerAnimState.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/ReplicaSpawn.h"

#include <cmath>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// An RV customer's Dennis, which Event_Denis_C leaves alone too.
bool rv_dennis(UObject* pawn)
{
    FunctionCall has(pawn, STR("ActorHasTag"));
    return has.set<FName>("Tag", FName(STR("RV"), FNAME_Add)) && has.invoke() &&
           has.get<bool>("ReturnValue").value_or(false);
}

} // namespace

std::vector<UObject*> dennis_pawns()
{
    std::vector<UObject*> found;
    find_all_of(STR("Customer_Denis_C"), found);
    std::vector<UObject*> out;
    for (UObject* pawn : found)
    {
        if (live_actor(pawn) && !pending_kill(pawn) && !rv_dennis(pawn))
        {
            out.push_back(pawn);
        }
    }
    return out;
}

UObject* sound_pawn(UObject* self, bool on_pawn)
{
    // The animation Blueprint's outer is the mesh, whose outer is the pawn.
    UObject* mesh = on_pawn || !self ? nullptr : self->GetOuterPrivate();
    return on_pawn ? self : mesh ? mesh->GetOuterPrivate() : nullptr;
}

bool has_controller(UObject* pawn)
{
    return actor_field(pawn, STR("Controller")) != nullptr;
}

float ground_speed(UObject* pawn)
{
    UObject* movement = field_object(pawn, STR("CharacterMovement"));
    const auto* v = movement ? movement->GetValuePtrByPropertyNameInChain<core::Vec3>(STR("Velocity")) : nullptr;
    return v ? std::sqrt(v->x * v->x + v->y * v->y) : 0.f;
}

bool write_gait(UObject* pawn, float speed, std::uint8_t movement_state)
{
    UObject* instance = anim_instance(field_object(pawn, STR("Mesh")));
    auto* speed_field = instance ? instance->GetValuePtrByPropertyNameInChain<float>(STR("Speed")) : nullptr;
    auto* state_field =
        instance ? instance->GetValuePtrByPropertyNameInChain<std::uint8_t>(STR("AiMovementState")) : nullptr;
    if (!speed_field || !state_field)
    {
        return false;
    }
    *speed_field = speed;
    *state_field = movement_state;
    return true;
}

bool play_dennis_sound(UObject* pawn, const std::string& sound, bool interrupt, bool on_pawn)
{
    UObject* target = on_pawn ? pawn : anim_instance(field_object(pawn, STR("Mesh")));
    UObject* asset = target ? find_or_load_object(sound) : nullptr;
    FunctionCall call(target, on_pawn ? STR("DenisSounds") : STR("PlaySound"));
    return asset && call.set<UObject*>("NewSound", asset) && call.set<bool>("CanInterrupt?", interrupt) &&
           call.invoke();
}

std::optional<core::DennisBombState> read_bomb_state(UObject* pawn)
{
    UObject* movement = field_object(pawn, STR("CharacterMovement"));
    const auto* v = movement ? movement->GetValuePtrByPropertyNameInChain<core::Vec3>(STR("Velocity")) : nullptr;
    const auto cooldown = read_bool_property(pawn, STR("bIsBoombCooldown"));
    const auto hit_react = read_bool_property(pawn, STR("isHitReact"));
    if (!v || !cooldown || !hit_react)
    {
        return std::nullopt;
    }
    return core::DennisBombState{actor_location(pawn), std::sqrt(v->x * v->x + v->y * v->y + v->z * v->z), *cooldown,
                                 *hit_react};
}

bool throw_bomb(UObject* pawn)
{
    // ThrowBomb sets the cooldown only when the throw montage started.
    return FunctionCall(pawn, STR("ThrowBomb")).invoke() &&
           read_bool_property(pawn, STR("bIsBoombCooldown")).value_or(false);
}

} // namespace gsscoop::game
