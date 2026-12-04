#include "TrashBins.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"

#include <algorithm>
#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr float k_step = 0.01f;

} // namespace

bool is_bin(UObject* actor)
{
    return actor && is_a(actor, L"TrashBin");
}

std::size_t count_bins()
{
    std::vector<UObject*> found;
    UObjectGlobals::FindAllOf(STR("TrashBin"), found);
    return static_cast<std::size_t>(
        std::count_if(found.begin(), found.end(), [](UObject* b) { return live_actor(b); }));
}

std::string bin_level_text(const core::BinLevel& level)
{
    return std::format("{:.0f}{}", level.capacity, level.full ? " (full)" : "");
}

core::BinLevel bin_level(UObject* bin)
{
    core::BinLevel level;
    if (const auto* capacity = bin ? bin->GetValuePtrByPropertyNameInChain<float>(STR("CurrentCapacity")) : nullptr)
    {
        level.capacity = *capacity;
    }
    level.full = read_bool_property(bin, STR("bIsFullTrashBin")).value_or(false);
    return level;
}

void write_bin_level(UObject* bin, const core::BinLevel& level)
{
    if (auto* capacity = bin ? bin->GetValuePtrByPropertyNameInChain<float>(STR("CurrentCapacity")) : nullptr)
    {
        *capacity = level.capacity;
    }
    write_bool_property(bin, STR("bIsFullTrashBin"), level.full);
}

void set_bin_level(UObject* bin, const core::BinLevel& level)
{
    if (!bin || core::same_level(bin_level(bin), level))
    {
        return;
    }
    // The Blueprint redraws (fill mesh, flies, sound) in OnTrashBinCapacityUpdated, which the native calls
    // fire with the level they end on, so the last call has to land on the host's level. EmptyTrash is only
    // for an empty bin: on the container it also destroys the bags lying inside, which litter sync owns.
    if (level.capacity <= k_step)
    {
        if (bin_level(bin).capacity > k_step)
        {
            empty_bin(bin);
        }
    }
    else
    {
        float from = bin_level(bin).capacity;
        if (from > level.capacity - k_step)
        {
            from = 0.f;
        }
        write_bin_level(bin, core::BinLevel{from, level.full});
        fill_bin(bin, level.capacity - from, true);
    }
    write_bin_level(bin, level);
}

bool empty_bin(UObject* bin)
{
    FunctionCall empty(bin, STR("EmptyTrash"));
    return empty.invoke();
}

bool fill_bin(UObject* bin, float amount, bool ignore_limit)
{
    FunctionCall fill(bin, STR("UpdateTrashBinCapacity"));
    return fill.set<float>("TrashCapacity", amount) && fill.set<bool>("IgnoreLimit", ignore_limit) && fill.invoke();
}

bool holds_trash_bag(UObject* pawn)
{
    UObject* held = pawn ? actor_field(pawn, STR("HandleActor")) : nullptr;
    return held && is_a(held, L"BigTrashBag");
}

bool click_bin(UObject* bin, UObject* pawn, UObject* component)
{
    FunctionCall click(bin, STR("SimpleInteraction"));
    return click.set<UObject*>("Pawn", pawn) && click.set<UObject*>("UPrimitiveComponent", component) && click.invoke();
}

} // namespace gsscoop::game
