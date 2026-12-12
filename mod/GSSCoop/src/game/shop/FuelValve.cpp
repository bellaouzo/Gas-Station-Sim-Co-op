#include "FuelValve.h"

#include "core/protocol/ActionMessages.h"
#include "core/sync/FuelTankSync.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/PlayerActions.h"
#include "game/players/LocalPlayer.h"

#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "fuel";
constexpr const char* k_click_path = "/Game/Blueprints/Buildings/FuelStation/FuelWheel.FuelWheel_C:SimpleInteraction";
constexpr float k_max_distance = 500.f; // cm between the client's wheel and the host's

float distance_squared(const core::Vec3& a, const core::Vec3& b)
{
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

UObject* nearest_wheel(const core::Vec3& pos)
{
    std::vector<UObject*> wheels;
    find_all_of(STR("FuelWheel_C"), wheels);
    UObject* best = nullptr;
    float best_d = k_max_distance * k_max_distance;
    for (UObject* wheel : wheels)
    {
        if (!live_actor(wheel))
        {
            continue;
        }
        if (const float d = distance_squared(actor_location(wheel), pos); d <= best_d)
        {
            best = wheel;
            best_d = d;
        }
    }
    return best;
}

// The wheel's 3 s turn; the tanker starts pouring when it ends.
bool turning(UObject* wheel)
{
    FunctionCall playing(field_object(wheel, STR("Timeline_0")), STR("IsPlaying"));
    return playing.valid() && playing.invoke() && playing.get<bool>("ReturnValue").value_or(false);
}

} // namespace

void FuelValve::install(HookRegistry& hooks)
{
    hooks.block(k_click_path, k_system, [this](HookCall& call) { return blocks(call.self()); });
    m_actions.handle(core::k_action_fuel_valve,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_request(from, args); });
}

void FuelValve::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_suppressed = ctx.suppressed;
    m_running = true;
}

void FuelValve::stop()
{
    m_running = false;
    m_pending.reset();
    m_wheel = FWeakObjectPtr();
}

// Only while the host's customers and tankers are shown here: then this game has no tanker of its own.
bool FuelValve::blocks(UObject* wheel)
{
    if (!m_running || m_role != core::Role::Client || !m_suppressed || !live_actor(wheel))
    {
        return false;
    }
    if (!m_pending)
    {
        m_pending = actor_location(wheel);
        m_wheel = FWeakObjectPtr(wheel);
        log_info(k_system, "asked the host to turn the fuel tank valve");
    }
    return true;
}

void FuelValve::tick(SyncContext& ctx)
{
    m_suppressed = ctx.suppressed;
    if (!m_running || !m_pending)
    {
        return;
    }
    const core::Bytes args = core::encode_fuel_valve(core::FuelValveArgs{*std::exchange(m_pending, std::nullopt)});
    m_actions.request(ctx, core::k_action_fuel_valve, core::k_no_entity, args,
                      [this](const core::ActionOutcome& outcome) { on_outcome(outcome); });
}

void FuelValve::on_outcome(const core::ActionOutcome& outcome)
{
    UObject* wheel = std::exchange(m_wheel, FWeakObjectPtr()).Get();
    if (outcome.status != core::ActionStatus::Accepted)
    {
        log_info(k_system, std::format("the host did not turn the valve (status {}); is a tanker waiting there?",
                                       static_cast<int>(outcome.status)));
        return;
    }
    log_info(k_system, "the host turned the fuel tank valve");
    // Only the look: this game has no tanker waiting on it.
    if (m_running && live_actor(wheel) && !turning(wheel))
    {
        FunctionCall(wheel, STR("StartAnimation")).invoke();
    }
}

core::ActionReply FuelValve::on_request(core::PlayerId from, std::span<const std::uint8_t> data)
{
    const auto args = core::decode_fuel_valve(data);
    if (!args)
    {
        return {core::ActionStatus::BadArgs, {}, std::nullopt};
    }
    UObject* wheel = m_running && m_role == core::Role::Host ? nearest_wheel(args->pos) : nullptr;
    if (!wheel)
    {
        log_warn(k_system, std::format("player {} turned a fuel tank valve that isn't in this world; ignored", from));
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    if (turning(wheel))
    {
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    // As if the host's own player had clicked it; the wheel itself looks for the waiting tanker driver.
    FunctionCall click(wheel, STR("SimpleInteraction"));
    UObject* pawn = field_object(find_local_controller(), STR("Pawn"));
    const bool called = click.set<UObject*>("Pawn", pawn) && click.invoke();
    const bool turned = called && turning(wheel);
    log_info(k_system, std::format("player {} turned the fuel tank valve; {}", from,
                                   turned   ? "the tanker pours once it has turned"
                                   : called ? "nothing happened (no tanker waiting, or the valve opens by itself)"
                                            : "could not call SimpleInteraction"));
    return turned ? core::ActionReply{} : core::ActionReply{core::ActionStatus::Denied, {}, std::nullopt};
}

} // namespace gsscoop::game
