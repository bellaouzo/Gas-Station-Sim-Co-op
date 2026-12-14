#include "KeyItemTools.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{

using namespace RC::Unreal;

struct KeyItemTools::Tool
{
    const char* id;
    const char* name;
    const char* meta;
    const char* what;
    const wchar_t* item;
};

namespace
{

// The PC Tools tab sells them from a gas station level for a price (DT_KeyItemsUnlockingDemoMapka): the hammer
// from level 3 for 575, the airbrush from level 5 for 1250.
const KeyItemTools::Tool k_tools[] = {
    {"keyitem:hammer", "Unlock hammer (wall editing)",
     "Puts the hammer on the host's tool wheel for free. Walls need the station closed and gas station level 3. "
     "Clients buy their own in PC Tools",
     "hammer", L"/Game/DLC001_Customization/Blueprints/Tools/Hammer/Hammer_BP.Hammer_BP_C"},
    {"keyitem:airbrush", "Unlock airbrush (stickers, sticker designs)",
     "Puts the airbrush on the host's tool wheel for free. A sticker design is for sale in its picker once the gas "
     "station reaches the design's level; it costs money. Clients buy their own airbrush in PC Tools",
     "airbrush", L"/Game/DLC001_Customization/Blueprints/Tools/DecalTool/DecalSprayingTool_BP.DecalSprayingTool_BP_C"},
};

UObject* inventory(const ToolContext& ctx)
{
    return ctx.pawn ? field_object(ctx.pawn, STR("ItemInventory")) : nullptr;
}

std::optional<bool> has_item(UObject* items, const wchar_t* item)
{
    if (!items)
    {
        return std::nullopt;
    }
    FunctionCall call(items, STR("HasKeyItem"));
    if (!call.set<RawSoftPtr>("KeyItemClass", soft_ptr(item)) || !call.invoke())
    {
        return std::nullopt;
    }
    return call.get<bool>("ReturnValue");
}

} // namespace

void KeyItemTools::rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    UObject* items = inventory(ctx);
    for (const Tool& tool : k_tools)
    {
        auto row = tool_row(tool.id, core::ToolCategory::Unlocks, "UN", tool.name, tool.meta, "Unlock");
        if (const auto has = has_item(items, tool.item))
        {
            row.have = *has ? "owned" : "not owned";
        }
        out.push_back(std::move(row));
    }
}

ToolResult KeyItemTools::give(const ToolContext& ctx, const Tool& tool)
{
    UObject* items = inventory(ctx);
    const auto before = has_item(items, tool.item);
    if (!before)
    {
        return failed("the host's ItemInventory or its HasKeyItem isn't reachable");
    }
    if (*before)
    {
        return failed(std::format("the host already has the {}", tool.what));
    }
    FunctionCall add(items, STR("AddSoftItem"));
    if (!(add.set<RawSoftPtr>("ItemSoftClass", soft_ptr(tool.item)) && add.set<std::int32_t>("Quantity", 1) &&
          add.set<bool>("IgnoreLimit", true) && add.invoke()))
    {
        return failed("InventoryComponent:AddSoftItem failed");
    }
    FunctionCall unblock(ctx.game_state, STR("UnblockItem"));
    const bool unblocked = unblock.set<RawSoftPtr>("ItemClass", soft_ptr(tool.item)) && unblock.invoke();
    if (has_item(items, tool.item) != true)
    {
        return failed(std::format("AddSoftItem ran but the inventory still has no {}", tool.what));
    }
    return done(unblocked ? std::format("Gave the host the {}; it is on the tool wheel", tool.what)
                          : std::format("Gave the host the {}, but GSSGameState:UnblockItem failed", tool.what));
}

std::optional<ToolResult> KeyItemTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount)
{
    for (const Tool& tool : k_tools)
    {
        if (id == tool.id)
        {
            return give(ctx, tool);
        }
    }
    return std::nullopt;
}

} // namespace gsscoop::game
