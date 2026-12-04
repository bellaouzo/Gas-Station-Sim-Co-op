#pragma once
// Money & stats rows (wallet, popularity) and the station tank rows of Fuel.
#include "game/economy/Wallet.h"
#include "game/mirror/MirrorTargets.h"
#include "game/shop/FuelTank.h"
#include "ToolSet.h"

#include <cstdint>

namespace gsscoop::game
{

class EconomyTools final : public ToolSet
{
  public:
    void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) override;
    std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) override;
    void forget() override;

    // Money and Fuel steps; false for anything else or when the game refused.
    bool undo(const core::UndoStep& step, double now);

  private:
    struct Popularity
    {
        std::int32_t level{};
        std::int32_t cap{};
        std::int32_t bar{}; // progress points in one level
    };

    std::optional<Popularity> popularity(double now);
    ToolResult add_money(double amount, double now);
    ToolResult remove_money(core::GiveAmount amount, double now);
    ToolResult add_popularity(const ToolContext& ctx, core::GiveAmount amount);
    ToolResult max_popularity(const ToolContext& ctx);
    bool update_happy(RC::Unreal::UObject* game_state, std::int32_t count);
    ToolResult add_fuel(float litres, double now);
    ToolResult fill_tank(core::GiveAmount amount, double now, bool whole);
    ToolResult empty_tank(double now);

    Wallet m_wallet;
    FuelTank m_tank;
    SingletonCache m_singletons;
};

} // namespace gsscoop::game
