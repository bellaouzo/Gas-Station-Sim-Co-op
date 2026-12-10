#include "GarageTools.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "ProductTools.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <set>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_count_interval = 2.0;

// AShelf.CompatibileItemClasses is TArray<TSubclassOf<AItem>>; Products is TArray<FProductsStruct>, which
// starts with the item class. AGSSWheeledVehicle.VehiclesParts is TArray<AVehiclePart*>.
const ArrayLayout k_compatible{L"CompatibileItemClasses", sizeof(void*)};
const ArrayLayout k_products{L"Products", 0x10, {{L"ItemClass", 0x0, 8}}};
const ArrayLayout k_parts{L"VehiclesParts", sizeof(void*)};

std::vector<UObject*> live_of(const wchar_t* class_name)
{
    std::vector<UObject*> found;
    UObjectGlobals::FindAllOf(class_name, found);
    std::erase_if(found, [](UObject* o) { return !live_actor(o); });
    return found;
}

void add_classes(UObject* shelf, const ArrayLayout& layout, const std::set<std::string>& keys,
                 std::vector<UClass*>& out)
{
    const RawArray* list = layout.array(shelf);
    for (std::int32_t i = 0; list && list->data && i < list->num && i < 256; ++i)
    {
        auto* cls = *reinterpret_cast<UClass**>(layout.entry(*list, i));
        if (cls && std::find(out.begin(), out.end(), cls) == out.end() && keys.contains(narrow(cls->GetPathName())))
        {
            out.push_back(cls);
        }
    }
}

struct GarageShelf
{
    UObject* shelf{};
    std::vector<UClass*> classes; // the car parts it takes or holds
};

// Shelves that take or hold a car part: the workshop's tire, mirror and scratch remover stands.
std::vector<GarageShelf> garage_shelves(const std::set<std::string>& keys)
{
    std::vector<GarageShelf> out;
    for (UObject* shelf : live_of(STR("Shelf")))
    {
        if (read_bool_property(shelf, L"bIsGhost").value_or(false))
        {
            continue;
        }
        GarageShelf g{shelf, {}};
        add_classes(shelf, k_compatible, keys, g.classes);
        add_classes(shelf, k_products, keys, g.classes);
        if (!g.classes.empty())
        {
            out.push_back(std::move(g));
        }
    }
    return out;
}

std::int32_t space_for(UObject* shelf, UClass* cls)
{
    FunctionCall call(shelf, STR("HasProductSpace"));
    if (!call.set<UClass*>("ItemToCheck", cls) || !call.invoke())
    {
        return 0;
    }
    return std::max(call.get<std::int32_t>("AmountOfSpace").value_or(0), 0);
}

std::int32_t amount_of(UObject* shelf, UClass* cls)
{
    FunctionCall call(shelf, STR("GetItemAmount"));
    if (!call.set<UClass*>("ItemToCheck", cls) || !call.invoke())
    {
        return 0;
    }
    return call.get<std::int32_t>("ReturnValue").value_or(0);
}

bool add_product(UObject* shelf, UClass* cls, std::int32_t count)
{
    FunctionCall call(shelf, STR("AddProduct"));
    return call.set<UClass*>("ItemClass", cls) && call.set<std::int32_t>("Amount", count) && call.invoke();
}

std::vector<UObject*> broken_parts(UObject* vehicle)
{
    std::vector<UObject*> out;
    const RawArray* parts = k_parts.array(vehicle);
    for (std::int32_t i = 0; parts && parts->data && i < parts->num && i < 64; ++i)
    {
        UObject* part = *reinterpret_cast<UObject**>(k_parts.entry(*parts, i));
        if (part && live_actor(part) && read_bool_property(part, L"bIsBroken").value_or(false))
        {
            out.push_back(part);
        }
    }
    return out;
}

std::set<std::string> key_set(const ProductTools& products)
{
    const auto keys = products.car_part_keys();
    return {keys.begin(), keys.end()};
}

} // namespace

void GarageTools::forget()
{
    m_stock_text.clear();
    m_lift_text.clear();
    m_next_count = 0;
}

void GarageTools::count(double now)
{
    if (now < m_next_count)
    {
        return;
    }
    m_next_count = now + k_count_interval;
    const auto keys = key_set(m_products);
    if (keys.empty())
    {
        m_stock_text = "car parts not read yet";
    }
    else
    {
        const auto shelves = garage_shelves(keys);
        std::int64_t parts = 0;
        std::size_t full = 0;
        for (const auto& g : shelves)
        {
            bool room = false;
            for (UClass* cls : g.classes)
            {
                parts += amount_of(g.shelf, cls);
                room = room || space_for(g.shelf, cls) > 0;
            }
            full += room ? 0 : 1;
        }
        m_stock_text = shelves.empty() ? "no garage shelves"
                                       : std::format("{} parts, {} of {} shelves full", parts, full, shelves.size());
    }
    int cars = 0;
    std::size_t broken = 0;
    for (UObject* lift : live_of(STR("CarLift")))
    {
        if (UObject* car = actor_field(lift, L"CurrentVehicle"))
        {
            ++cars;
            broken += broken_parts(car).size();
        }
    }
    m_lift_text = std::format("{} car{}, {} broken part{}", cars, cars == 1 ? "" : "s", broken, broken == 1 ? "" : "s");
}

void GarageTools::rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    using core::ToolCategory;
    count(ctx.now);
    auto row = tool_row("garage:stock", ToolCategory::Maintenance, "GA", "Fill garage shelves",
                        "Every tire, mirror and part the workshop shelves take, to full", "Fill");
    row.have = m_stock_text;
    out.push_back(std::move(row));
    row = tool_row("garage:fix", ToolCategory::Maintenance, "GA", "Fix the cars on the lifts",
                   "Marks every broken part of a car on a lift as fixed, as a won minigame does", "Fix");
    row.have = m_lift_text;
    out.push_back(std::move(row));
}

ToolResult GarageTools::fill_shelves()
{
    const auto keys = key_set(m_products);
    if (keys.empty())
    {
        return failed("the car parts in DT_All_Items haven't been read yet");
    }
    const auto shelves = garage_shelves(keys);
    if (shelves.empty())
    {
        return failed("no shelf here takes car parts; is the workshop built?");
    }
    std::int64_t added = 0;
    for (const auto& g : shelves)
    {
        // Share the room first, in case the parts share one capacity, then top up whatever is left.
        const auto n = static_cast<std::int32_t>(g.classes.size());
        for (std::int32_t i = 0; i < n; ++i)
        {
            const std::int32_t space = space_for(g.shelf, g.classes[i]);
            const std::int32_t share = (space + (n - i) - 1) / (n - i);
            if (share > 0 && add_product(g.shelf, g.classes[i], share))
            {
                added += share;
            }
        }
        for (UClass* cls : g.classes)
        {
            const std::int32_t space = space_for(g.shelf, cls);
            if (space > 0 && add_product(g.shelf, cls, space))
            {
                added += space;
            }
        }
    }
    m_next_count = 0;
    if (added == 0)
    {
        return failed(std::format("the {} garage shelves are already full, or AddProduct failed", shelves.size()));
    }
    return done(std::format("Put {} car parts on {} garage shelves", added, shelves.size()));
}

ToolResult GarageTools::fix_cars()
{
    int cars = 0;
    int fixed = 0;
    int failed_parts = 0;
    for (UObject* lift : live_of(STR("CarLift")))
    {
        UObject* car = actor_field(lift, L"CurrentVehicle");
        if (!car)
        {
            continue;
        }
        ++cars;
        for (UObject* part : broken_parts(car))
        {
            FunctionCall call(part, STR("UpdateVehiclePart"));
            const bool ok = call.set<bool>("Broken", false) && call.set<bool>("WasFixedSuccessfully", true) &&
                            call.invoke() && !read_bool_property(part, L"bIsBroken").value_or(true);
            ok ? ++fixed : ++failed_parts;
        }
    }
    m_next_count = 0;
    if (cars == 0)
    {
        return failed("no car on a lift");
    }
    if (fixed == 0 && failed_parts == 0)
    {
        return failed(std::format("the {} car{} on the lifts {} no broken parts", cars, cars == 1 ? "" : "s",
                                  cars == 1 ? "has" : "have"));
    }
    std::string text = std::format("Fixed {} part{} on {} car{} on the lifts", fixed, fixed == 1 ? "" : "s", cars,
                                   cars == 1 ? "" : "s");
    if (failed_parts > 0)
    {
        text += std::format("; {} stayed broken (VehiclePart:UpdateVehiclePart)", failed_parts);
    }
    return fixed > 0 ? done(text) : failed(text);
}

std::optional<ToolResult> GarageTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount)
{
    (void)ctx;
    (void)amount;
    if (id == "garage:stock")
    {
        return fill_shelves();
    }
    if (id == "garage:fix")
    {
        return fix_cars();
    }
    return std::nullopt;
}

} // namespace gsscoop::game
