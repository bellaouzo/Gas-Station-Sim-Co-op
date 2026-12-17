// ShelfShare's access to the game's shelves: finding them, reading what is on one and setting a product's count.
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "ShelfShare.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr std::int64_t k_max_count = std::numeric_limits<std::int32_t>::max();
constexpr std::int32_t k_unread = std::numeric_limits<std::int32_t>::min(); // GetItemAmount could not be called

} // namespace

// AShelf.Products is TArray<FProductsStruct>; each entry starts with the product's UClass*.
const ArrayLayout ShelfShare::k_products{L"Products", 0x10, {{L"ItemClass", 0x0, 8}}};
const LayoutTable ShelfShare::k_layout{"shelf sharing", {{L"/Script/GSS2.Shelf", {&k_products}}}};

std::vector<core::NetId> ShelfShare::shelf_ids(EntityRegistry& entities)
{
    if (!m_shelf_class)
    {
        m_shelf_class = find_object_as<UClass>(STR("/Script/GSS2.Shelf"));
    }
    if (!m_shelf_class)
    {
        return {};
    }
    return entities.ids_where("shelves", [this](UObject* obj) { return obj->IsA(m_shelf_class); });
}

std::vector<std::pair<core::NetId, UObject*>> ShelfShare::shelves(EntityRegistry& entities)
{
    std::vector<std::pair<core::NetId, UObject*>> out;
    for (const core::NetId id : shelf_ids(entities))
    {
        if (UObject* obj = entities.actor(id))
        {
            out.emplace_back(id, obj);
        }
    }
    return out;
}

UClass* ShelfShare::item_class(const std::string& path)
{
    if (auto it = m_classes.find(path); it != m_classes.end())
    {
        if (UObject* cached = it->second.Get())
        {
            return static_cast<UClass*>(cached);
        }
    }
    auto* cls = find_object_as<UClass>(widen(path));
    if (cls)
    {
        m_classes[path] = FWeakObjectPtr(cls);
    }
    else if (m_missing_logged.insert(path).second)
    {
        log_warn("shelves", std::format("product class '{}' isn't loaded here yet; its shelf update waits", path));
    }
    return cls;
}

const std::string& ShelfShare::path_of(UClass* cls)
{
    auto [it, added] = m_paths.try_emplace(cls);
    // the address may belong to a newer class once the old one is collected
    if (added || it->second.cls.Get() != cls)
    {
        it->second = ClassPath{FWeakObjectPtr(cls), narrow(cls->GetPathName())};
    }
    return it->second.path;
}

std::optional<std::int32_t> ShelfShare::amount(UObject* shelf, UClass* item)
{
    FunctionCall call(shelf, STR("GetItemAmount"));
    if (!call.set<UClass*>("ItemToCheck", item) || !call.invoke())
    {
        return std::nullopt;
    }
    return call.get<std::int32_t>("ReturnValue");
}

// Items that just sold out may already be gone from Products, so they are asked for too.
std::vector<FWeakObjectPtr> ShelfShare::known_classes(core::NetId id)
{
    std::vector<FWeakObjectPtr> out;
    if (const core::StockCounts* known = m_stock.known_counts(id))
    {
        for (const auto& [item, amount] : *known)
        {
            if (UClass* cls = item_class(item))
            {
                out.emplace_back(cls);
            }
        }
    }
    return out;
}

ShelfShare::Reading ShelfShare::reading(UObject* shelf, const std::vector<FWeakObjectPtr>& known)
{
    Reading out;
    const auto add = [&out](UClass* cls) {
        if (cls && std::find(out.classes.begin(), out.classes.end(), cls) == out.classes.end())
        {
            out.classes.push_back(cls);
        }
    };
    if (const RawArray* products = k_products.array(shelf);
        products && products->data && products->num > 0 && products->num < 1000)
    {
        for (std::int32_t i = 0; i < products->num; ++i)
        {
            add(*reinterpret_cast<UClass**>(k_products.entry(*products, i)));
        }
    }
    for (const FWeakObjectPtr& cls : known)
    {
        add(static_cast<UClass*>(cls.Get()));
    }
    FunctionCall call(shelf, STR("GetItemAmount"));
    out.amounts.reserve(out.classes.size());
    for (UClass* cls : out.classes)
    {
        const bool ok = call.set<UClass*>("ItemToCheck", cls) && call.invoke();
        out.amounts.push_back(ok ? call.get<std::int32_t>("ReturnValue").value_or(k_unread) : k_unread);
    }
    return out;
}

core::StockCounts ShelfShare::counts_of(const Reading& reading)
{
    core::StockCounts counts;
    for (std::size_t i = 0; i < reading.classes.size(); ++i)
    {
        if (reading.amounts[i] != k_unread)
        {
            counts[path_of(reading.classes[i])] = reading.amounts[i];
        }
    }
    return counts;
}

core::StockCounts ShelfShare::read(core::NetId id, UObject* shelf)
{
    return counts_of(reading(shelf, known_classes(id)));
}

std::optional<std::int32_t> ShelfShare::set_amount(UObject* shelf, const std::string& item, std::int32_t target)
{
    UClass* cls = item_class(item);
    if (!cls)
    {
        return std::nullopt;
    }
    const auto current = amount(shelf, cls);
    if (!current)
    {
        return std::nullopt;
    }
    const std::int64_t diff = std::int64_t{target} - *current;
    if (diff != 0)
    {
        const auto step = static_cast<std::int32_t>(std::min<std::int64_t>(diff > 0 ? diff : -diff, k_max_count));
        FunctionCall call(shelf, diff > 0 ? STR("AddProduct") : STR("RemoveProduct"));
        const bool ok = call.set<UClass*>("ItemClass", cls) && call.set<std::int32_t>("Amount", step) && call.invoke();
        if (!ok)
        {
            if (m_failed_logged.insert(item).second)
            {
                log_error("shelves", std::format("could not change {} on a shelf: AddProduct or RemoveProduct "
                                                 "is missing or has other parameters",
                                                 item));
            }
            return std::nullopt;
        }
    }
    return amount(shelf, cls);
}

} // namespace gsscoop::game
