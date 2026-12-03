#pragma once
#include "MirrorTargets.h"
#include "core/protocol/MirrorMessages.h"
#include "core/protocol/Protocol.h"
#include "core/session/Session.h"
#include "platform/Config.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UFunction;
} // namespace RC::Unreal

namespace gsscoop::game
{

class EntityRegistry;
class HookCall;
class HookRegistry;

// Repeats the host's calls of the functions in the call table (MirrorTables.cpp) on every client, with
// the same arguments as export text. Only the host sends and clients never forward, so a replayed call
// can't come back. A listed call made inside another listed call isn't sent: the client's replay of the
// outer one makes it.
class CallForward
{
  public:
    // once, when the mod loads; only switched-on entries get hooks
    void install(HookRegistry& hooks, const platform::Config& config);

    void start(core::Role role, EntityRegistry& entities);
    void stop();

    void tick(core::Session& session);                                                // host: sends the calls
    void on_call(EntityRegistry& entities, const core::ForwardedCallMsg& msg, double now);  // client

  private:
    enum Problem
    {
        Unknown,
        Off,
        NotEntity,
        NoTarget,
        NoFunction,
        BadArg,
        TooLong,
        WrongClass,
        Blocked,
        Replayed,
        Sent,
    };

    void on_pre(std::uint16_t index, HookCall& call);
    void on_post(std::uint16_t index);
    bool on_block(std::uint16_t index);
    std::optional<core::ForwardedCallMsg> capture(std::uint16_t index, HookCall& call);
    RC::Unreal::UObject* target(EntityRegistry& entities, std::uint16_t index, core::NetId entity, double now);
    bool fill_args(std::uint16_t index, RC::Unreal::UFunction* fn, std::uint8_t* parms, RC::Unreal::UObject* obj,
                   const std::vector<core::TextValue>& args);
    void problem(std::uint16_t index, Problem kind, const std::string& what);

    std::vector<bool> m_active;
    std::vector<std::vector<std::string>> m_keep_default;
    // one per listed call in progress on the host, innermost last; empty when it isn't sent
    std::vector<std::optional<core::ForwardedCallMsg>> m_open;
    std::vector<core::Message> m_outgoing;
    EntityRegistry* m_entities{};
    SingletonCache m_singletons;
    ProblemLog m_problems;
    core::Role m_role{core::Role::Host};
    bool m_running{};
};

} // namespace gsscoop::game
