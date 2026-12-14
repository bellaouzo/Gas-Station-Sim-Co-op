#pragma once
#include "core/protocol/MessageList.h"
#include "core/protocol/MirrorMessages.h"
#include "CustomerLookup.h"
#include "game/SyncSystem.h"
#include "MirrorTargets.h"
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
class CallForward final : public SyncSystem
{
  public:
    // config and customers must outlive this
    CallForward(const platform::Config& config, const CustomerLookup& customers)
        : m_config(config), m_customers(customers)
    {
    }

    // once, when the mod loads; only switched-on entries get hooks
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override; // host: sends the calls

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

    void on_call(EntityRegistry& entities, const core::ForwardedCallMsg& msg, double now); // client
    void on_pre(std::uint16_t index, HookCall& call);
    void on_post(std::uint16_t index);
    bool on_block(std::uint16_t index);
    std::optional<core::ForwardedCallMsg> capture(std::uint16_t index, HookCall& call);
    RC::Unreal::UObject* target(EntityRegistry& entities, std::uint16_t index, core::NetId entity, double now);
    bool fill_args(std::uint16_t index, RC::Unreal::UFunction* fn, std::uint8_t* parms, RC::Unreal::UObject* obj,
                   const std::vector<core::TextValue>& args);
    void problem(std::uint16_t index, Problem kind, const std::string& what);

    const platform::Config& m_config;
    const CustomerLookup& m_customers;
    std::vector<bool> m_active;
    std::vector<std::vector<std::string>> m_keep_default;
    // one per listed call in progress on the host, innermost last; empty when it isn't sent
    std::vector<std::optional<core::ForwardedCallMsg>> m_open;
    std::uint64_t m_open_frame{};
    core::MessageList m_outgoing;
    EntityRegistry* m_entities{};
    SingletonCache m_singletons;
    ProblemLog m_problems;
};

} // namespace gsscoop::game
