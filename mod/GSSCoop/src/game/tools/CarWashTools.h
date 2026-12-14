#pragma once
// Car wash rows: the pump pressure, the pump trash, the cars in the wash stations and the automatic wash. The
// host's own game changes them; the car wash and door syncs carry them to the clients.
#include "core/tools/ToolPresets.h"
#include "ToolSet.h"

#include <string>

namespace gsscoop::game
{

class CarWashTools final : public ToolSet
{
  public:
    void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) override;
    std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) override;
    void forget() override;

  private:
    void count(double now);
    ToolResult set_pressure(core::PumpLevel level);
    ToolResult remove_trash();
    ToolResult finish_cars();
    ToolResult automatic_on(const ToolContext& ctx);

    std::string m_pressure_text;
    std::string m_automatic_text;
    std::size_t m_trash{};
    double m_next_count{};
};

} // namespace gsscoop::game
