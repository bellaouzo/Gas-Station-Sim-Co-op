#pragma once
// The Host tools tab renders on the UE4SS GUI thread: it reads snapshots published here and queues
// commands that the game thread runs on its next tick.
#include "core/tools/ToolLog.h"
#include "core/tools/ToolRows.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace gsscoop::game
{

struct HostToolsView
{
    enum class Access
    {
        Menu,   // no save loaded: only the Saves rows
        Host,   // hosting, or no session
        Client, // joined someone: nothing to do here
    };
    Access access{Access::Menu};
    std::vector<core::ToolRow> rows;
    std::vector<core::ToolLogEntry> log;
    std::string morning;   // the clock Skip to morning goes to
    std::string test_save; // the configured backup's row id, if it exists
};

namespace tools_cmd
{
struct Run
{
    std::string id;
    core::GiveAmount amount{core::GiveAmount::One};
};
struct Undo
{
    std::uint32_t entry{};
};
} // namespace tools_cmd

using HostToolsCommand = std::variant<tools_cmd::Run, tools_cmd::Undo>;

class HostToolsBridge
{
  public:
    void publish(HostToolsView view)
    {
        auto shared = std::make_shared<const HostToolsView>(std::move(view));
        std::lock_guard lock(m_mutex);
        m_view = std::move(shared);
    }

    // The tab reads this only while it is drawn.
    std::shared_ptr<const HostToolsView> view() const
    {
        m_read_at.store(clock_ms(), std::memory_order_relaxed);
        std::lock_guard lock(m_mutex);
        return m_view;
    }

    // The tab was drawn in the last few seconds, so a new view is worth building.
    bool watched() const { return clock_ms() - m_read_at.load(std::memory_order_relaxed) < k_watched_ms; }

    void push(HostToolsCommand command)
    {
        std::lock_guard lock(m_mutex);
        m_commands.push_back(std::move(command));
    }

    std::vector<HostToolsCommand> take_commands()
    {
        std::lock_guard lock(m_mutex);
        return std::exchange(m_commands, {});
    }

  private:
    static constexpr std::int64_t k_watched_ms = 3000;

    static std::int64_t clock_ms()
    {
        using namespace std::chrono;
        return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    }

    mutable std::atomic<std::int64_t> m_read_at{-k_watched_ms};
    mutable std::mutex m_mutex;
    std::shared_ptr<const HostToolsView> m_view{std::make_shared<const HostToolsView>()};
    std::vector<HostToolsCommand> m_commands;
};

} // namespace gsscoop::game
