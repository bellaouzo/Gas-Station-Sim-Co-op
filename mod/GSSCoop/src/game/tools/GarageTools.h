#pragma once
// Garage rows: fill the garage shelves, a garage customer parked on a free lift, and fix the cars on the
// lifts. The host's own game changes them; the shelf, customer and garage syncs carry the result to the clients.
#include "LiftCustomer.h"
#include "ToolSet.h"

#include <string>
#include <vector>

namespace gsscoop::game
{

class ProductTools;

class GarageTools final : public ToolSet
{
  public:
    explicit GarageTools(ProductTools& products) : m_products(products) {}

    void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) override;
    std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) override;
    std::vector<ToolResult> later(const ToolContext& ctx) override;
    void forget() override;

  private:
    void count(double now);
    ToolResult fill_shelves();
    ToolResult fix_cars();

    ProductTools& m_products;
    std::string m_stock_text;
    std::string m_lift_text;
    std::string m_free_text;
    LiftCustomer m_lift_customer;
    double m_next_count{};
};

} // namespace gsscoop::game
