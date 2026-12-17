// PuppetManager: a puppet's walk and run animation from how fast its player moves.
#include "core/protocol/CustomerMessages.h"
#include "game/customers/replicas/CustomerAnimState.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "PuppetLayout.h"
#include "PuppetManager.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::UObject;
using namespace puppet;

// Running starts above this share of the player's walk speed and stops below the second one.
constexpr float k_run_enter = 1.2f;
constexpr float k_run_exit = 1.1f;
constexpr float k_speed_smoothing = 0.15f; // seconds
constexpr float k_moving = 10.f;           // cm/s
constexpr float k_min_walk_rate = 0.5f;
constexpr float k_max_walk_rate = 2.f;
constexpr float k_walk_rate_step = 0.01f; // smaller changes aren't visible
// EMovementGroundType
constexpr std::uint8_t k_ground_walk = 0;
constexpr std::uint8_t k_ground_run = 2;

void set_ground_type(UObject* actor, std::uint8_t type)
{
    FunctionCall call(actor, STR("SetMovementGroundType"));
    if (call.set<std::uint8_t>("NewMovementGroundType", type))
    {
        call.invoke();
    }
}

// The character keeps it and its body animation copies it; set both so the walk cycle matches at once.
void set_walk_rate(UObject* actor, float rate)
{
    k_walk_speed_multiplier.set(actor, rate);
    k_anim_walk_speed_multiplier.set(anim_instance(field_object(actor, STR("Mesh"))), rate);
}

} // namespace

float PuppetManager::player_walk_speed()
{
    if (m_walk_speed < 0.f)
    {
        UObject* cdo =
            find_object_as<UObject>(STR("/Game/Blueprints/PlayerCharacter_BP.Default__PlayerCharacter_BP_C"));
        m_walk_speed = k_max_walk_speed.get(field_object(cdo, STR("CharacterMovement"))).value_or(0.f);
        if (m_walk_speed <= 0.f)
        {
            log_warn("game", "can't read the player's walk speed; puppets won't run");
        }
    }
    return m_walk_speed;
}

void PuppetManager::animate(UObject* actor, Puppet& p, const core::Pose& pose, double now)
{
    p.anim.write(actor, core::k_pose_anim_ground, 0); // on foot, walking
    const double dt = now - p.last_time;
    const bool have_last = p.last_time >= 0.0 && dt > 0.0;
    const core::Vec3 last = p.last_pos;
    p.last_pos = pose.pos;
    p.last_time = now;
    if (!have_last)
    {
        return;
    }
    // Horizontal only: the customer animation has no jump or fall, so a jump in place stays idle.
    const auto inv = static_cast<float>(1.0 / dt);
    const core::Vec3 vel{(pose.pos.x - last.x) * inv, (pose.pos.y - last.y) * inv, 0.f};
    UObject* movement = field_object(actor, STR("CharacterMovement"));
    set_velocity(movement, vel);

    const float alpha = std::min(1.f, static_cast<float>(dt) / k_speed_smoothing);
    p.speed += (std::sqrt(vel.x * vel.x + vel.y * vel.y) - p.speed) * alpha;
    const float walk = player_walk_speed();
    const bool running = walk > 0.f && p.speed > walk * (p.running ? k_run_exit : k_run_enter);
    if (running != p.running)
    {
        p.running = running;
        set_ground_type(actor, running ? k_ground_run : k_ground_walk);
    }
    // Play the walk cycle as fast as the player moves so the feet don't slide. The run keeps its own rate.
    float rate = -1.f;
    if (!running && p.speed > k_moving && p.anim_base_speed > 0.f)
    {
        rate = std::clamp(p.speed / p.anim_base_speed, k_min_walk_rate, k_max_walk_rate);
    }
    else if (running)
    {
        rate = 1.f;
    }
    if (rate >= 0.f && std::abs(rate - p.walk_rate) >= k_walk_rate_step)
    {
        p.walk_rate = rate;
        set_walk_rate(actor, rate);
    }
}

} // namespace gsscoop::game
