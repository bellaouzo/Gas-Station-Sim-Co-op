#pragma once
// Customers rows: customers of each kind, several at once, the game's special visitors, and sending
// every customer away. All of it runs in the host's AIManager, so clients get the cars and people
// through customer sync.
#include "ToolSet.h"

#include <cstddef>
#include <cstdint>

namespace gsscoop::game
{

class CustomerTools final : public ToolSet
{
  public:
    void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) override;
    std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) override;
    void forget() override;

  private:
    ToolResult spawn(const ToolContext& ctx, std::uint8_t type, const char* what, int count);
    ToolResult rush(const ToolContext& ctx, core::GiveAmount amount);
    ToolResult walk_in(const ToolContext& ctx, core::GiveAmount amount);
    ToolResult controller_cheat(const ToolContext& ctx, const wchar_t* function, const char* text);
    ToolResult send_home(const ToolContext& ctx);
    ToolResult remove_all(const ToolContext& ctx);

    std::size_t m_customers{};
    double m_next_count{};
};

} // namespace gsscoop::game
