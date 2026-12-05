#pragma once
// A joined client's copies of the host's workers (docs/systems/workers.md): their jobs, AI and wages
// don't run while it is joined, so they can't restock, clean or pay for the host's station twice.
// Game thread only.
#include "core/Every.h"
#include "game/SyncSystem.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace gsscoop::game
{

class WorkerFreeze final : public SyncSystem
{
  public:
    void install(HookRegistry& hooks) override;
    void detach() override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    std::string dump() const override;

  private:
    struct Rule
    {
        std::string_view path;
        std::string_view what;
        std::uint64_t skipped{};
    };

    bool on_call(Rule& rule);
    void stop_ai();
    void restart_ai();

    std::vector<Rule> m_rules;
    // brain components whose logic this stopped, restarted when the session ends
    std::vector<RC::Unreal::FWeakObjectPtr> m_stopped;
    core::Every m_sweep{1.0};
    bool m_freeze{};
};

} // namespace gsscoop::game
