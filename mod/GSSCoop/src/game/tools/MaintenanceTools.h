#pragma once
// Dirt & wear rows: register dirt, trash bins, litter and dirt around the player, the car wash pump and
// the graffiti event. Each changes the host's game only; register wear, bin and litter sync carry it
// to the clients.
#include "core/Every.h"
#include "core/tools/ToolPresets.h"
#include "game/engine/ReplicaSpawn.h"
#include "ToolSet.h"

#include <cstddef>
#include <string>

namespace gsscoop::game
{

class MaintenanceTools final : public ToolSet
{
  public:
    void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) override;
    std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) override;
    void forget() override;

  private:
    void count(double now);
    ToolResult registers(core::RegisterDirt dirt);
    ToolResult fill_bins();
    ToolResult empty_bins();
    ToolResult drop_litter(const ToolContext& ctx, core::GiveAmount amount);
    ToolResult drop_dirt(const ToolContext& ctx, core::GiveAmount amount);
    ToolResult clog_car_wash(core::GiveAmount amount);
    ToolResult send_dennis(const ToolContext& ctx);

    ReplicaSpawner m_spawner;
    std::string m_register_text;
    std::size_t m_bins{};
    core::Every m_count{2.0};
};

} // namespace gsscoop::game
