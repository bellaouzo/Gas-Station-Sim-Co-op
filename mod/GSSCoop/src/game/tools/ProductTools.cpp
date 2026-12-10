#include "ProductTools.h"

#include "core/sync/StockSync.h"
#include "game/building/MapPurchases.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"
#include "game/mirror/MirrorTargets.h"
#include "game/shop/WarehouseShare.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <Unreal/Engine/UDataTable.hpp>
#include <Unreal/FText.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// FItemTestStruct (GSS2.hpp), the DT_All_Items row.
constexpr std::size_t k_row_size = 0xC0;
constexpr std::size_t k_row_text = 0x10;
constexpr std::size_t k_row_class = 0x58;
constexpr std::size_t k_row_main = 0xB4;
constexpr std::size_t k_row_sub = 0xB5;
constexpr std::size_t k_row_dlc = 0xB6;
constexpr std::size_t k_row_orderable = 0xB7;
constexpr std::size_t k_row_tag = 0xB8;
// ECategoryFilter
constexpr std::uint8_t k_main_products = 2;
constexpr std::uint8_t k_main_car_parts = 3;
constexpr std::uint8_t k_main_ice_creams = 5;

constexpr std::int32_t k_restock_count = 50;
constexpr double k_lock_interval = 10.0;
constexpr double k_load_retry = 5.0;

struct Kind
{
    std::uint8_t value;
    const char* name;
    const char* tag;
};

// EItemTypeCategory
constexpr Kind k_kinds[] = {
    {14, "Snacks", "SN"},         {15, "Drinks", "DR"},     {16, "Ice cream", "IC"}, {17, "Alcohol", "AL"},
    {18, "Tobacco", "TB"},        {19, "Newspapers", "NP"}, {20, "Car care", "CC"},  {21, "Hats", "HT"},
    {22, "Glasses", "GL"},        {23, "Toys", "TY"},       {24, "Soft toys", "ST"}, {25, "Pastries", "PA"},
    {26, "Premium drinks", "PD"}, {29, "Car parts", "CP"},  {35, "Oil", "OL"},       {36, "Batteries", "CP"},
};

struct Tool
{
    std::uint8_t choice; // ECircularMenuChoice
    const char* name;
};

constexpr Tool k_tools[] = {{1, "Broom"},  {2, "Vacuum gun"},  {3, "Trash bag"}, {6, "Spray can"}, {7, "Jerry can"},
                            {8, "Hammer"}, {9, "Paint brush"}, {15, "Wrench"},   {18, "Rag"},      {19, "Plunger"}};

std::string name_at(const std::uint8_t* p)
{
    FName name;
    std::memcpy(&name, p, sizeof(name));
    return narrow(name.ToString());
}

const Kind* kind_of(std::uint8_t sub)
{
    for (const auto& kind : k_kinds)
    {
        if (kind.value == sub)
        {
            return &kind;
        }
    }
    return nullptr;
}

// EItemTypeCategory car parts, oil and batteries: what the garage shelves hold.
bool is_garage_kind(std::uint8_t sub)
{
    return sub == 29 || sub == 35 || sub == 36;
}

std::string item_key(const std::string& id)
{
    return id.substr(std::string_view("item:").size());
}

} // namespace

void ProductTools::forget()
{
    m_products.clear();
    m_loaded = false;
    m_inventory.reset();
    m_singletons.clear();
    m_next_load = 0;
    m_next_locks = 0;
}

void ProductTools::load(const ToolContext& ctx)
{
    if (m_loaded || ctx.now < m_next_load || !ctx.game_state)
    {
        return;
    }
    m_next_load = ctx.now + k_load_retry;
    auto** table = ctx.game_state->GetValuePtrByPropertyNameInChain<UObject*>(STR("DTAllItems"));
    if (!table || !*table || !is_a(*table, L"DataTable"))
    {
        if (!std::exchange(m_load_logged, true))
        {
            log_warn("tools", "GSSGameState.DTAllItems isn't a data table; no product rows");
        }
        return;
    }
    auto* data = static_cast<UDataTable*>(*table);
    UScriptStruct* row_struct = data->GetRowStruct();
    if (!row_struct || static_cast<std::size_t>(row_struct->GetPropertiesSize()) < k_row_size)
    {
        if (!std::exchange(m_load_logged, true))
        {
            log_warn("tools", "DT_All_Items rows are smaller than FItemTestStruct; no product rows");
        }
        return;
    }
    for (const auto& pair : data->GetRowMap())
    {
        const std::uint8_t* row = pair.Value;
        const std::uint8_t main = row[k_row_main];
        if (!row[k_row_orderable] || (main != k_main_products && main != k_main_car_parts && main != k_main_ice_creams))
        {
            continue;
        }
        Product p;
        p.key = narrow(soft_ptr_path(*reinterpret_cast<const RawSoftPtr*>(row + k_row_class)));
        if (p.key.empty() || p.key == "None")
        {
            continue;
        }
        p.name = narrow(reinterpret_cast<const FText*>(row + k_row_text)->ToString());
        if (p.name.empty())
        {
            p.name = core::pretty_name(narrow(pair.Key.ToString()));
        }
        const Kind* kind = kind_of(row[k_row_sub]);
        p.kind = kind ? kind->name : main == k_main_car_parts ? "Car parts" : "Products";
        p.tag = kind ? kind->tag : "PR";
        p.unlock_tag = name_at(row + k_row_tag);
        p.dlc = row[k_row_dlc];
        p.car_part = main == k_main_car_parts || is_garage_kind(row[k_row_sub]);
        m_products.push_back(std::move(p));
    }
    std::sort(m_products.begin(), m_products.end(),
              [](const Product& a, const Product& b) { return a.kind != b.kind ? a.kind < b.kind : a.name < b.name; });
    m_loaded = true;
    log_info("tools", std::format("{} products read from DT_All_Items", m_products.size()));
}

void ProductTools::check_locks(const ToolContext& ctx)
{
    if (ctx.now < m_next_locks)
    {
        return;
    }
    m_next_locks = ctx.now + k_lock_interval;
    UObject* actions = m_singletons.find(L"ActionManagerSubsystem", ctx.now);
    for (auto& p : m_products)
    {
        p.locked = !gameplay_unlocked(actions, ctx.game_state, p.unlock_tag, p.dlc);
    }
}

UObject* ProductTools::inventory(double now)
{
    return m_inventory.get(now, find_warehouse_inventory);
}

void ProductTools::rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    load(ctx);
    check_locks(ctx);
    UObject* inv = inventory(ctx.now);
    const core::StockCounts counts = inv ? inventory_counts(inv) : core::StockCounts{};
    if (!m_products.empty())
    {
        out.push_back(tool_row("item:restock", core::ToolCategory::Items, "IT", "Restock everything",
                               std::format("Warehouse +{} of each unlocked product", k_restock_count), "Restock"));
    }
    for (const auto& p : m_products)
    {
        auto row = tool_row("item:" + p.key, core::ToolCategory::Items, p.tag, p.name,
                            p.kind + (p.locked ? ", shelf product, locked" : ", shelf product"), "Give", true);
        const auto it = counts.find(p.key);
        row.have = std::format("warehouse {}", it == counts.end() ? 0 : it->second);
        out.push_back(std::move(row));
    }
    for (const auto& tool : k_tools)
    {
        out.push_back(tool_row(std::format("tool:{}", tool.choice), core::ToolCategory::Items, "TL", tool.name,
                               "Tool, into your hands", "Spawn"));
    }
}

bool ProductTools::change(UObject* inv, const std::string& key, std::int32_t count)
{
    FunctionCall call(inv, count > 0 ? STR("AddSoftItem") : STR("RemoveSoftItem"));
    return call.set<RawSoftPtr>("ItemSoftClass", soft_ptr(widen(key))) &&
           call.set<std::int32_t>("Quantity", count > 0 ? count : -count) &&
           (count < 0 || call.set<bool>("IgnoreLimit", true)) && call.invoke();
}

ToolResult ProductTools::give(const ToolContext& ctx, const Product& product, core::GiveAmount amount)
{
    UObject* inv = inventory(ctx.now);
    if (!inv)
    {
        return failed("the warehouse inventory wasn't found");
    }
    std::int64_t room = 0;
    if (amount == core::GiveAmount::Max)
    {
        FunctionCall call(inv, STR("GetAvailableCapacity"));
        room = call.invoke() ? call.get<std::int32_t>("ReturnValue").value_or(0) : 0;
    }
    const auto count = static_cast<std::int32_t>(core::amount_count(amount, room));
    if (count <= 0)
    {
        return failed("the warehouse is full");
    }
    if (!change(inv, product.key, count))
    {
        return failed("AddSoftItem failed for " + product.name);
    }
    core::UndoStep undo{core::UndoStep::Kind::Stock, 0.0, {{product.key, count}}};
    return done(std::format("Gave {} {}", count, product.name), std::move(undo));
}

ToolResult ProductTools::restock(const ToolContext& ctx)
{
    UObject* inv = inventory(ctx.now);
    if (!inv)
    {
        return failed("the warehouse inventory wasn't found");
    }
    core::UndoStep undo{core::UndoStep::Kind::Stock, 0.0, {}};
    for (const auto& p : m_products)
    {
        if (!p.locked && change(inv, p.key, k_restock_count))
        {
            undo.stock.emplace_back(p.key, k_restock_count);
        }
    }
    if (undo.stock.empty())
    {
        return failed("no product could be added");
    }
    const auto n = undo.stock.size();
    return done(std::format("Restocked {} products, {} each", n, k_restock_count), std::move(undo));
}

ToolResult ProductTools::spawn_tool(const ToolContext& ctx, std::uint8_t choice, const char* name)
{
    FunctionCall call(ctx.pawn, STR("SpawnTool"));
    if (!call.set<std::uint8_t>("ToolChoice", choice) || !call.invoke())
    {
        return failed(std::string("PlayerCharacter:SpawnTool failed for the ") + name);
    }
    return done(std::string("Spawned the ") + name + " (the game skips tools that are still locked)");
}

std::optional<ToolResult> ProductTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount)
{
    if (id == "item:restock")
    {
        return restock(ctx);
    }
    if (id.starts_with("item:"))
    {
        const std::string key = item_key(std::string(id));
        const auto it =
            std::find_if(m_products.begin(), m_products.end(), [&](const Product& p) { return p.key == key; });
        return it == m_products.end() ? failed("no such product") : give(ctx, *it, amount);
    }
    for (const auto& tool : k_tools)
    {
        if (id == std::format("tool:{}", tool.choice))
        {
            return spawn_tool(ctx, tool.choice, tool.name);
        }
    }
    return std::nullopt;
}

std::vector<std::string> ProductTools::car_part_keys() const
{
    std::vector<std::string> keys;
    for (const auto& p : m_products)
    {
        if (p.car_part)
        {
            keys.push_back(p.key);
        }
    }
    return keys;
}

bool ProductTools::remove(const std::vector<std::pair<std::string, std::int32_t>>& stock, double now)
{
    UObject* inv = inventory(now);
    bool ok = inv != nullptr;
    for (const auto& [key, count] : stock)
    {
        ok = inv && change(inv, key, -count) && ok;
    }
    return ok;
}

} // namespace gsscoop::game
