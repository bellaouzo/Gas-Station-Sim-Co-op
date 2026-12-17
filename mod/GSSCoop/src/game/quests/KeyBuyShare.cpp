#include "KeyBuyShare.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"
#include "game/Notices.h"

#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "quests";
// PC_Tool:TryUnlockItem calls it once the purchase went through: the item is in the buyer's inventory, the
// price paid and GlobalEventSubsystem.OnPlayerBought fired. The Blueprint then shows the new item popup.
constexpr const char* k_unlocked = "/Game/NewUI/PC/PcInnerTabs/PC_Tool_WBP.PC_Tool_WBP_C:OnItemUnlocked";
constexpr std::size_t k_max_queued = 16;

// FBasketItemStruct, the hooked event's Item: ItemToAdd first.
struct RawBasketItem
{
    RawSoftPtr item;
    std::uint8_t rest[0x40];
};
static_assert(sizeof(RawBasketItem) == 0x68);

} // namespace

void KeyBuyShare::install(HookRegistry& hooks)
{
    hooks.post(k_unlocked, k_system, [this](HookCall& call) { on_unlocked(call); });
}

void KeyBuyShare::routes(SyncRouter& router)
{
    router.on<core::KeyItemBoughtMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::KeyItemBoughtMsg& m) { on_report(ctx, from, m); });
    router.on<core::KeyItemsBoughtMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::KeyItemsBoughtMsg& m) { on_list(ctx, m); });
}

void KeyBuyShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
}

void KeyBuyShare::stop()
{
    SyncSystem::stop();
    m_sync.reset();
    m_bought_here.clear();
    m_pending.clear();
    m_popup.clear();
    m_singletons.clear();
    m_poll.reset();
    m_granted = 0;
}

void KeyBuyShare::on_unlocked(HookCall& call)
{
    const auto* basket = call.param<RawBasketItem>("Item");
    if (!m_running || !basket || m_bought_here.size() >= k_max_queued)
    {
        return;
    }
    const std::string item = narrow(soft_ptr_path(basket->item));
    if (!item.empty() && item != "None")
    {
        m_bought_here.push_back(item);
    }
}

void KeyBuyShare::tick(SyncContext& ctx)
{
    if (!m_running || (m_role == core::Role::Client && !ctx.session.active()))
    {
        return;
    }
    for (const std::string& item : std::exchange(m_bought_here, {}))
    {
        bought(ctx, item, ctx.session.local_id());
    }
    if (m_poll.due(ctx.now))
    {
        std::erase_if(m_pending, [&](const std::string& item) { return grant(item, ctx.now); });
    }
}

void KeyBuyShare::bought(SyncContext& ctx, const std::string& item, core::PlayerId by)
{
    const std::string name = short_class_name(item);
    if (m_role == core::Role::Client)
    {
        if (m_sync.report(item))
        {
            ctx.out.to_host(core::KeyItemBoughtMsg{item});
            log_info(k_system, std::format("this player bought the {}; the host gives every player one", name));
        }
        return;
    }
    if (!m_sync.add(item))
    {
        return;
    }
    if (by != ctx.session.local_id())
    {
        m_pending.push_back(item);
        std::erase_if(m_pending, [&](const std::string& i) { return grant(i, ctx.now); });
    }
    log_info(k_system, std::format("player {} bought the {}; every player gets one", by, name));
    ctx.out.broadcast(core::KeyItemsBoughtMsg{m_sync.items()});
}

bool KeyBuyShare::is_key_item(const std::string& item)
{
    UClass* cls = m_classes.load_class(item);
    UObject* defaults = cls ? static_cast<UObject*>(cls->GetClassDefaultObject()) : nullptr;
    return defaults && is_a(defaults, L"KeyItem");
}

void KeyBuyShare::on_report(SyncContext& ctx, core::PlayerId from, const core::KeyItemBoughtMsg& msg)
{
    if (!m_running || m_role != core::Role::Host)
    {
        return;
    }
    if (!m_sync.has(msg.item) && !is_key_item(msg.item))
    {
        log_warn(k_system, std::format("player {} bought {}, which isn't a key item here; ignored", from, msg.item));
        return;
    }
    bought(ctx, msg.item, from);
}

void KeyBuyShare::on_list(SyncContext& ctx, const core::KeyItemsBoughtMsg& msg)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    for (std::string& item : m_sync.receive(msg.items))
    {
        m_pending.push_back(std::move(item));
    }
    std::erase_if(m_pending, [&](const std::string& item) { return grant(item, ctx.now); });
}

// What PC_Tool:TryUnlockItem does for the buyer, minus the price and OnPlayerBought: the quest that waits
// for the purchase counts it once, through the quest sync.
bool KeyBuyShare::grant(const std::string& item, double now)
{
    const KeyGrant result = m_grants.give(item, now);
    const std::string name = short_class_name(item);
    switch (result)
    {
    case KeyGrant::Wait:
        return false;
    case KeyGrant::Had:
        log_info(k_system, std::format("another player bought the {}; this player has one already", name));
        return true;
    case KeyGrant::Failed:
        log_warn(k_system, std::format("could not give this player the {}", name));
        return true;
    case KeyGrant::Given:
        break;
    }
    ++m_granted;
    FunctionCall unblock(m_singletons.find(L"GSSGameState", now), STR("UnblockItem"));
    if (!unblock.set<RawSoftPtr>("ItemClass", soft_ptr(widen(item))) || !unblock.invoke())
    {
        log_warn(k_system, std::format("gave the {}, but GSSGameState:UnblockItem failed", name));
    }
    const std::string shown = m_popup.show(item, m_grants.local().controller(now), now);
    log_info(k_system, std::format("another player bought the {}; this player got one too{}", name,
                                   shown.empty() ? ", but the new item popup didn't show" : ""));
    m_notices.add(std::format("Another player bought the {}. You have one too", shown.empty() ? "tool" : shown));
    return true;
}

void KeyBuyShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (m_running && !m_sync.items().empty())
    {
        ctx.out.to_player(id, core::KeyItemsBoughtMsg{m_sync.items()});
    }
}

std::string KeyBuyShare::dump() const
{
    return std::format("key buys: {} bought, {} waiting to be given, {} given here", m_sync.items().size(),
                       m_pending.size(), m_granted);
}

} // namespace gsscoop::game
