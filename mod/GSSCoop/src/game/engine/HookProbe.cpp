#include "HookProbe.h"

#include "HookRegistry.h"
#include "Log.h"

#include <Unreal/UObject.hpp>

#include <cstdint>
#include <format>
#include <string>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_system = "probe";

std::string who(const HookCall& call)
{
    return call.self() ? narrow(call.self()->GetName()) : std::string("?");
}

const char* task_result_text(std::uint8_t r)
{
    switch (r)
    {
    case 0:
        return "TaskSuccess";
    case 1:
        return "TaskFalse";
    case 2:
        return "TaskIgnore";
    }
    return "?";
}

} // namespace

void add_hook_probe(HookRegistry& hooks)
{
    hooks.post("/Script/GSS2.GSSPlayerState:AddMoney", k_system, [](HookCall& c) {
        log_info(k_system, std::format("AddMoney on {}: money={:.2f} quantity={:.2f}", who(c),
                                       c.get<float>("money").value_or(-1.f), c.get<float>("Quantity").value_or(-1.f)));
    });
    hooks.post("/Script/GSS2.GSSPlayerState:SubtractMoney", k_system, [](HookCall& c) {
        log_info(k_system, std::format("SubtractMoney on {}: money={:.2f} quantity={:.2f}", who(c),
                                       c.get<float>("money").value_or(-1.f), c.get<float>("Quantity").value_or(-1.f)));
    });
    hooks.pre("/Game/Blueprints/AICharacters/AIHumanBase_BP.AIHumanBase_BP_C:Task Result", k_system, [](HookCall& c) {
        log_info(k_system, std::format("Task Result on {}: money={:.2f} result={}", who(c),
                                       c.get<float>("money").value_or(-1.f),
                                       task_result_text(c.get<std::uint8_t>("TaskResult").value_or(255))));
    });
}

} // namespace gsscoop::game
