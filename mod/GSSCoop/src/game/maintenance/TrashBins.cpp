#include "TrashBins.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"

#include <algorithm>
#include <format>
#include <optional>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr float k_step = 0.01f;

const Prop<float> k_current_capacity{L"CurrentCapacity"};
const Prop<float> k_single_max{L"SingleTrashMax"};
const Prop<float> k_max_capacity{L"MaxCapacity"};
const Prop<bool> k_full{L"bIsFullTrashBin"};
// only the small bin has it
const Prop<UObject*> k_open_mesh{L"SM_Trashbin_open", Miss::Quiet};
const Prop<UObject*> k_static_mesh{L"StaticMesh"};
const LayoutTable k_layout{
    "trash bins",
    {{L"/Script/GSS2.TrashBin", {&k_current_capacity, &k_single_max, &k_max_capacity, &k_full}},
     {L"/Script/Engine.StaticMeshComponent", {&k_static_mesh}},
     {L"/Game/Blueprints/Buildings/A_Decoration/TrashBinSmall_BP.TrashBinSmall_BP_C", {&k_open_mesh}}}};

} // namespace

bool check_bin_layout(std::string_view system)
{
    return check_layout(system, k_layout);
}

bool is_bin(UObject* actor)
{
    return actor && is_a(actor, L"TrashBin");
}

std::size_t count_bins()
{
    std::vector<UObject*> found;
    find_all_of(STR("TrashBin"), found);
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
    level.capacity = k_current_capacity.get(bin).value_or(level.capacity);
    level.full = k_full.get(bin).value_or(false);
    return level;
}

void write_bin_level(UObject* bin, const core::BinLevel& level)
{
    k_current_capacity.set(bin, level.capacity);
    k_full.set(bin, level.full);
}

std::optional<float> set_bin_level(UObject* bin, const core::BinLevel& level)
{
    if (!bin || core::same_level(bin_level(bin), level))
    {
        return std::nullopt;
    }
    // The Blueprint redraws (the fill mesh, flies, sound) in OnTrashBinCapacityUpdated, which the native calls
    // fire with the level they end on, so the last call has to land on the host's level. EmptyTrash is only
    // for an empty bin: on the container it also destroys the bags lying inside, which litter sync owns.
    std::optional<float> percent;
    if (level.capacity <= k_step)
    {
        if (bin_level(bin).capacity > k_step)
        {
            empty_bin(bin);
            percent = 0.f;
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
        // Like a throw (IgnoreLimit off) when one throw could add this much. The native turns down more than
        // SingleTrashMax at once, or a level past MaxCapacity, and then neither fills nor redraws.
        const float amount = level.capacity - from;
        const auto max = k_max_capacity.get(bin);
        const auto single = k_single_max.get(bin);
        const bool over = (max && level.capacity > *max) || (single && amount > *single);
        for (const bool ignore_limit : {over, true})
        {
            FunctionCall fill(bin, STR("UpdateTrashBinCapacity"));
            if (fill.set<float>("TrashCapacity", amount) && fill.set<bool>("IgnoreLimit", ignore_limit) &&
                fill.invoke() && fill.get<bool>("ReturnValue").value_or(true))
            {
                percent = fill.get<float>("TrashBinCapacityInPercent");
                break;
            }
            if (ignore_limit)
            {
                break;
            }
        }
    }
    write_bin_level(bin, level);
    return percent;
}

bool redraw_bin(UObject* bin, float capacity, float percent)
{
    FunctionCall call(bin, STR("OnTrashBinCapacityUpdated"));
    return call.set<float>("TrashCapacity", capacity) && call.set<float>("TrashBinCapacityInPercent", percent) &&
           call.invoke();
}

float bin_percent(UObject* bin, float capacity)
{
    const auto max = k_max_capacity.get(bin);
    return max && *max > 0.f ? std::clamp(capacity / *max * 100.f, 0.f, 100.f) : 0.f;
}

std::string bin_look(UObject* bin)
{
    UObject* component = k_open_mesh.get(bin).value_or(nullptr);
    UObject* mesh = k_static_mesh.get(component).value_or(nullptr);
    return mesh ? narrow(mesh->GetName()) : std::string{};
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
