#include "KeyItemTools.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// The PC Tools tab sells it from gas station level 3 for 575 (DT_KeyItemsUnlockingDemoMapka).
const wchar_t* const k_hammer = L"/Game/DLC001_Customization/Blueprints/Tools/Hammer/Hammer_BP.Hammer_BP_C";

UObject* inventory(const ToolContext& ctx)
{
    return ctx.pawn ? field_object(ctx.pawn, STR("ItemInventory")) : nullptr;
}

std::optional<bool> has_hammer(UObject* items)
{
    if (!items)
    {
        return std::nullopt;
    }
    FunctionCall call(items, STR("HasKeyItem"));
    if (!call.set<RawSoftPtr>("KeyItemClass", soft_ptr(k_hammer)) || !call.invoke())
    {
        return std::nullopt;
    }
    return call.get<bool>("ReturnValue");
}

} // namespace

void KeyItemTools::rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    auto row = tool_row("keyitem:hammer", core::ToolCategory::Unlocks, "UN", "Unlock hammer (wall editing)",
                        "Puts the hammer on the host's tool wheel for free. Walls need the station closed and "
                        "gas station level 3. Clients buy their own in PC Tools",
                        "Unlock");
    if (const auto has = has_hammer(inventory(ctx)))
    {
        row.have = *has ? "owned" : "not owned";
    }
    out.push_back(std::move(row));
}

ToolResult KeyItemTools::give_hammer(const ToolContext& ctx)
{
    UObject* items = inventory(ctx);
    const auto before = has_hammer(items);
    if (!before)
    {
        return failed("the host's ItemInventory or its HasKeyItem isn't reachable");
    }
    if (*before)
    {
        return failed("the host already has the hammer");
    }
    FunctionCall add(items, STR("AddSoftItem"));
    if (!(add.set<RawSoftPtr>("ItemSoftClass", soft_ptr(k_hammer)) && add.set<std::int32_t>("Quantity", 1) &&
          add.set<bool>("IgnoreLimit", true) && add.invoke()))
    {
        return failed("InventoryComponent:AddSoftItem failed");
    }
    FunctionCall unblock(ctx.game_state, STR("UnblockItem"));
    const bool unblocked = unblock.set<RawSoftPtr>("ItemClass", soft_ptr(k_hammer)) && unblock.invoke();
    if (has_hammer(items) != true)
    {
        return failed("AddSoftItem ran but the inventory still has no hammer");
    }
    return done(unblocked ? "Gave the host the hammer; it is on the tool wheel"
                          : "Gave the host the hammer, but GSSGameState:UnblockItem failed");
}

std::optional<ToolResult> KeyItemTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount)
{
    if (id == "keyitem:hammer")
    {
        return give_hammer(ctx);
    }
    return std::nullopt;
}

} // namespace gsscoop::game
