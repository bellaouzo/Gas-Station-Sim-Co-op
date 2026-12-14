#pragma once
// Items rows: every orderable product from DT_All_Items given into the warehouse, and the hand tools.
#include "core/Every.h"
#include "game/engine/CachedObject.h"
#include "game/mirror/MirrorTargets.h"
#include "ToolSet.h"

#include <cstdint>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{

class ProductTools final : public ToolSet
{
  public:
    void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) override;
    std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) override;
    void forget() override;

    // The class paths of the products DT_All_Items files under car parts; empty until the table is read.
    std::vector<std::string> car_part_keys() const;

    // Undo: takes each count back out of the warehouse.
    bool remove(const std::vector<std::pair<std::string, std::int32_t>>& stock, double now);

  private:
    struct Product
    {
        std::string key; // the warehouse's item class path
        std::string name;
        std::string kind; // "Snacks"
        std::string tag;
        std::string unlock_tag;
        std::uint8_t dlc{};
        bool locked{};
        bool car_part{};
    };

    void load(const ToolContext& ctx);
    void check_locks(const ToolContext& ctx);
    RC::Unreal::UObject* inventory(double now);
    bool change(RC::Unreal::UObject* inv, const std::string& key, std::int32_t count);
    ToolResult give(const ToolContext& ctx, const Product& product, core::GiveAmount amount);
    ToolResult restock(const ToolContext& ctx);
    ToolResult spawn_tool(const ToolContext& ctx, std::uint8_t choice, const char* name);

    std::vector<Product> m_products;
    bool m_loaded{};
    bool m_load_logged{};
    core::Every m_load{5.0}; // retried while the table is not there
    core::Every m_locks{10.0};
    SingletonCache m_singletons;
    CachedObject m_inventory;
};

} // namespace gsscoop::game
