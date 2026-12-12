#include "KeyPickupShare.h"

#include "core/protocol/UnlockMessages.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/Notices.h"
#include "UnlockTags.h"

#include <format>
#include <Unreal/AActor.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "quests";
const Prop<RawSoftPtr> k_item_class{L"ItemClass"}; // PickUpItem_Base_C
// PickUpItem_JerryCan_C:SimpleInteraction opens the HUD's tab holder after the base class adds the can.
constexpr const wchar_t* k_jerry_can = L"/Game/Blueprints/KeyItems/JerryCan_BP.JerryCan_BP_C";
constexpr const char* k_tab_holder = "UI.UnlockableWidgets.TabHolder";

// For the toast; logs use the class name.
std::string friendly_name(const std::string& item)
{
    if (item.find("JerryCan") != std::string::npos)
    {
        return "jerry can";
    }
    if (item.find("Picklock") != std::string::npos)
    {
        return "lockpick";
    }
    return "key item";
}

std::string item_name(const std::string& item)
{
    return short_class_name(item);
}

} // namespace

void KeyPickupShare::routes(SyncRouter& router)
{
    router.on<core::KeyPickupTakenMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::KeyPickupTakenMsg& m) { on_report(ctx, from, m); });
    router.on<core::KeyPickupsMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::KeyPickupsMsg& m) { on_list(ctx, m); });
}

void KeyPickupShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
}

void KeyPickupShare::stop()
{
    SyncSystem::stop();
    m_sync.reset();
    m_pickups.clear();
    m_pending.clear();
    m_singletons.clear();
    m_scan.reset();
    m_poll.reset();
    m_granted = 0;
}

void KeyPickupShare::scan(double now)
{
    if (!m_scan.due(now))
    {
        return;
    }
    std::vector<UObject*> found;
    UObjectGlobals::FindAllOf(STR("PickUpItem_Base_C"), found);
    for (UObject* pickup : found)
    {
        // Placed in the map, so every machine has it under the same path.
        if (!live_actor(pickup) || !pickup->HasAnyFlags(RF_WasLoaded))
        {
            continue;
        }
        const std::string path = narrow(pickup->GetPathName());
        if (m_sync.is_taken(path))
        {
            remove_pickup(path);
            continue;
        }
        const RawSoftPtr* item = k_item_class.ptr(pickup);
        if (!item || m_pickups.contains(path))
        {
            continue;
        }
        m_pickups[path] = Watched{FWeakObjectPtr(pickup), narrow(soft_ptr_path(*item))};
        log_verbose(k_system, std::format("watching the pickup {} ({})", narrow(pickup->GetName()),
                                          item_name(m_pickups[path].item)));
    }
}

void KeyPickupShare::tick(SyncContext& ctx)
{
    if (!m_running || (m_role == core::Role::Client && !ctx.session.active()))
    {
        return;
    }
    scan(ctx.now);
    if (!m_poll.due(ctx.now))
    {
        return;
    }
    std::erase_if(m_pending, [&](const core::KeyPickup& p) { return grant(p, ctx.now); });
    poll(ctx);
}

// A pickup that went away here while this player now has its item was picked up here.
void KeyPickupShare::poll(SyncContext& ctx)
{
    for (auto it = m_pickups.begin(); it != m_pickups.end();)
    {
        if (live_actor(it->second.actor.Get()))
        {
            ++it;
            continue;
        }
        const core::KeyPickup pickup{it->first, it->second.item};
        const auto has = has_item(pickup.item, ctx.now);
        if (!has)
        {
            ++it; // no player right now; look again
            continue;
        }
        it = m_pickups.erase(it);
        if (*has && !m_sync.is_taken(pickup.pickup))
        {
            taken(ctx, pickup, ctx.session.local_id());
        }
    }
}

void KeyPickupShare::taken(SyncContext& ctx, const core::KeyPickup& pickup, core::PlayerId by)
{
    if (m_role == core::Role::Client)
    {
        if (m_sync.report(pickup.pickup))
        {
            ctx.out.to_host(core::KeyPickupTakenMsg{pickup});
            log_info(k_system, std::format("this player picked up the {}; the host gives every player one",
                                           item_name(pickup.item)));
        }
        return;
    }
    if (!m_sync.take(pickup))
    {
        return;
    }
    if (by != ctx.session.local_id())
    {
        m_pending.push_back(pickup);
        std::erase_if(m_pending, [&](const core::KeyPickup& p) { return grant(p, ctx.now); });
    }
    log_info(k_system, std::format("player {} picked up the {}; every player gets one", by, item_name(pickup.item)));
    ctx.out.broadcast(core::KeyPickupsMsg{m_sync.taken()});
}

void KeyPickupShare::on_report(SyncContext& ctx, core::PlayerId from, const core::KeyPickupTakenMsg& msg)
{
    if (!m_running || m_role != core::Role::Host)
    {
        return;
    }
    core::KeyPickup pickup = msg.taken;
    if (const auto it = m_pickups.find(pickup.pickup); it != m_pickups.end())
    {
        pickup.item = it->second.item; // this world's own item for it
    }
    else if (!m_sync.is_taken(pickup.pickup))
    {
        UObject* actor = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, widen(pickup.pickup).c_str());
        const RawSoftPtr* item = actor && is_a(actor, STR("PickUpItem_Base_C")) ? k_item_class.ptr(actor) : nullptr;
        if (!item)
        {
            log_warn(k_system,
                     std::format("player {} picked up {}, which isn't a pickup here; ignored", from, pickup.pickup));
            return;
        }
        pickup.item = narrow(soft_ptr_path(*item));
    }
    taken(ctx, pickup, from);
}

void KeyPickupShare::on_list(SyncContext& ctx, const core::KeyPickupsMsg& msg)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    for (const core::KeyPickup& p : m_sync.receive(msg.taken))
    {
        m_pending.push_back(p);
    }
    std::erase_if(m_pending, [&](const core::KeyPickup& p) { return grant(p, ctx.now); });
}

std::optional<bool> KeyPickupShare::has_item(const std::string& item, double now)
{
    UObject* character = m_local.character(now);
    UObject* items = character ? field_object(character, STR("ItemInventory")) : nullptr;
    if (!items)
    {
        return std::nullopt;
    }
    // The check the pickup itself makes when a save loads.
    FunctionCall call(items, STR("FindSoftItem"));
    if (!call.set<RawSoftPtr>("ItemClass", soft_ptr(widen(item))) || !call.invoke())
    {
        return std::nullopt;
    }
    return call.get<bool>("ReturnValue");
}

// What the pickup's SimpleInteraction does for its own player, minus OnPlayerInteraction: the quest that
// waits for it finishes through the quest sync instead.
bool KeyPickupShare::grant(const core::KeyPickup& pickup, double now)
{
    if (m_local.game_loading(now) == true)
    {
        return false; // the save's inventory would replace it
    }
    const auto has = has_item(pickup.item, now);
    if (!has)
    {
        return false;
    }
    remove_pickup(pickup.pickup);
    const std::string name = item_name(pickup.item);
    if (*has)
    {
        log_info(k_system, std::format("another player picked up the {}; this player has one already", name));
        return true;
    }
    UObject* character = m_local.character(now);
    FunctionCall add(field_object(character, STR("ItemInventory")), STR("AddSoftItem"));
    if (!(add.set<RawSoftPtr>("ItemSoftClass", soft_ptr(widen(pickup.item))) && add.set<std::int32_t>("Quantity", 1) &&
          add.set<bool>("IgnoreLimit", true) && add.invoke()) ||
        has_item(pickup.item, now) != true)
    {
        log_warn(k_system, std::format("could not give this player the {}", name));
        return true;
    }
    if (widen(pickup.item) == k_jerry_can)
    {
        const bool unlocked =
            UnlockTags::set_ui(m_singletons.find(L"ActionManagerSubsystem", now), k_tab_holder, core::k_ui_unlocked);
        FunctionCall overlay(character, STR("GetPlayerOverlay"));
        UObject* widget = overlay.invoke() ? overlay.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
        FunctionCall show(widget, STR("ShowTabHolder"));
        if (!unlocked || !show.set<bool>("bEnable", true) || !show.invoke())
        {
            log_warn(k_system, "gave the jerry can, but the HUD's tab holder didn't open");
        }
    }
    ++m_granted;
    log_info(k_system, std::format("another player picked up the {}; this player got one too", name));
    m_notices.add(std::format("Another player found the {}. You have one too", friendly_name(pickup.item)));
    return true;
}

void KeyPickupShare::remove_pickup(const std::string& path)
{
    m_pickups.erase(path);
    UObject* actor = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, widen(path).c_str());
    if (live_actor(actor))
    {
        static_cast<AActor*>(actor)->K2_DestroyActor();
        log_info(k_system, std::format("removed the pickup {} here", narrow(actor->GetName())));
    }
}

void KeyPickupShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (m_running && !m_sync.taken().empty())
    {
        ctx.out.to_player(id, core::KeyPickupsMsg{m_sync.taken()});
    }
}

std::string KeyPickupShare::dump() const
{
    return std::format("key pickups: {} taken, {} lying here, {} waiting to be given, {} given here",
                       m_sync.taken().size(), m_pickups.size(), m_pending.size(), m_granted);
}

} // namespace gsscoop::game
