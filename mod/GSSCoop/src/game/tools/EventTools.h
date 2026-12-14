#pragma once
// Customers & events rows (the sandstorm, Elvis, the thief, cleaning, quests) and the delivery calls: the
// products truck, the tanker and fuel orders.
#include "core/Every.h"
#include "game/maintenance/LitterActors.h"
#include "game/shop/delivery/DeliveryQueue.h"
#include "ToolSet.h"

#include <cstdint>

namespace gsscoop::game
{

class EventTools final : public ToolSet
{
  public:
    void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) override;
    std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) override;
    void forget() override;
    // every frame, for the delivery calls
    void tick(const ToolContext& ctx);

  private:
    ToolResult controller_cheat(const ToolContext& ctx, const wchar_t* function, const char* text);
    ToolResult start_sandstorm(const ToolContext& ctx);
    ToolResult end_sandstorm(const ToolContext& ctx);
    ToolResult send_elvis(const ToolContext& ctx);
    ToolResult send_thief(const ToolContext& ctx);
    ToolResult clean(const ToolContext& ctx);
    ToolResult order_fuel(const ToolContext& ctx, core::GiveAmount amount);
    ToolResult call(const ToolContext& ctx, bool truck, bool tanker);
    RC::Unreal::UObject* storm(const ToolContext& ctx);

    LitterActors m_litter;
    ReplicaSpawner m_classes;
    DeliveryQueue m_truck{"tools", "/Game/Blueprints/Vehicles/ProductsTruck_BP.ProductsTruck_BP_C", "products truck"};
    DeliveryQueue m_tanker{"tools", "/Game/Blueprints/Vehicles/OilTruck_BP.OilTruck_BP_C", "tanker"};
    std::size_t m_litter_count{};
    core::Every m_litter_scan{3.0};
    core::Every m_queue{0.5};
};

} // namespace gsscoop::game
