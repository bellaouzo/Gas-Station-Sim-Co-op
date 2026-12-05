#pragma once
// Car wash rows: the pump pressure, the pump trash and the cars in the wash stations. The host's own
// game changes them; the car wash sync carries them to the clients.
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

    std::string m_pressure_text;
    std::size_t m_trash{};
    double m_next_count{};
};

} // namespace gsscoop::game
