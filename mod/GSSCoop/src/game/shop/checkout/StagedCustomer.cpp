#include "StagedCustomer.h"

#include "BeltClear.h"
#include "CashRegister.h"
#include "CheckoutLayout.h"
#include "game/customers/CustomerShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"
#include "StationQueue.h"

#include <format>
#include <optional>
#include <string>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FMemory.hpp>
#include <Unreal/UObject.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{

using namespace RC::Unreal;
using namespace cash;

namespace
{

// ACashShop
const Prop<float> k_since_spawn{L"TimeSinceLastSpawn", Miss::Quiet};
const Prop<float> k_max_gap{L"MaxBeltTimeToSpawnNextItem", Miss::Quiet};
const ArrayLayout k_items_to_scan{L"ItemsToScan", sizeof(void*)};

std::int32_t products_left(UObject* station)
{
    const RawArray* products = k_products_to_scan.array(station);
    std::int32_t left = 0;
    for (std::int32_t i = 0; products && products->data && i < products->num; ++i)
    {
        left += *reinterpret_cast<const std::int32_t*>(k_products_to_scan.entry(*products, i) + 0x8);
    }
    return left;
}

bool product_landed(UObject* product)
{
    FunctionCall landed(product, STR("GetProductLanded"));
    return landed.invoke() && landed.get<bool>("ReturnValue").value_or(false);
}

// The belt only moves a product once it has landed (AProduct::HandleLanding, half a second after its
// first hit). One that never lands stays where it spawned, and while it blocks every spawn point no
// new product comes. Returns the products waiting on the belt, for the log.
std::string land_products(UObject* station, std::int32_t& landed_now)
{
    const RawArray* items = k_items_to_scan.array(station);
    std::string out;
    for (std::int32_t i = 0; items && items->data && i < items->num && i < 64; ++i)
    {
        UObject* product = reinterpret_cast<UObject* const*>(items->data)[i];
        if (!live_actor(product))
        {
            continue;
        }
        const bool landed = product_landed(product);
        if (!landed && FunctionCall(product, STR("HandleLanding")).invoke())
        {
            ++landed_now;
        }
        const core::Vec3 at = actor_location(product);
        out += std::format("{}{} at ({:.0f}, {:.0f}, {:.0f}){}", out.empty() ? "" : ", ", class_name(product), at.x,
                           at.y, at.z, landed ? "" : " not landed");
    }
    return out.empty() ? "none" : out;
}

} // namespace

StagedCustomer::StagedCustomer(core::CheckoutBasketMsg basket, EntityRegistry& entities, CustomerShare& customers,
                               const ItemShare& items, ReplicaSpawner& classes)
    : m_basket(std::move(basket)), m_entities(&entities), m_customers(&customers), m_items(&items), m_classes(&classes)
{
}

UObject* StagedCustomer::station() const
{
    return m_entities->actor(m_basket.station);
}

bool StagedCustomer::stage()
{
    UObject* station = this->station();
    UObject* replica = m_customers->replica(m_basket.customer);
    if (!station || !replica)
    {
        return false; // not spawned yet
    }
    if (minigame_active(station))
    {
        return false; // this player is still checking someone out
    }
    if (!give_station_task(*m_classes, k_cash_task, replica, station))
    {
        m_failed = true;
        log_warn(k_system,
                 std::format("can't give customer {} a register task; it can't be served here", m_basket.customer));
        return false;
    }
    if (log_on(core::LogCat::Checkout))
    {
        log_verbose(k_system, "register before staging: " + register_state(station, replica));
    }
    give_basket(replica);
    if (const std::int32_t left = clear_leftovers(station); left > 0)
    {
        log_info(k_system, std::format("removed {} product(s) an earlier checkout left at register {}", left,
                                       narrow(station->GetName())));
    }
    // Written directly rather than with ShowProducts, which merges the customer's inventory into
    // ProductsToScan but skips product classes that aren't loaded yet. Calling both doubled the basket.
    clear_basket(station);
    if (write_basket(station) == 0)
    {
        m_failed = true;
        log_warn(k_system, std::format("none of customer {}'s products could be loaded; it can't be served here",
                                       m_basket.customer));
        return false;
    }
    const bool queued = call_with_actor(station, STR("AddToQueue"), "AICharacterBase", replica);
    set_waiting(station, true);
    m_replica = FWeakObjectPtr(replica);
    m_queued = true;
    log_info(k_system,
             std::format("host customer {} is at register {} with {}{}", m_basket.customer, narrow(station->GetName()),
                         describe(m_basket.items), queued ? "" : " (AddToQueue failed)"));
    if (log_on(core::LogCat::Checkout))
    {
        log_verbose(k_system, "register after staging: " + register_state(station, replica));
    }
    return true;
}

void StagedCustomer::unstage()
{
    UObject* replica = m_replica.Get();
    UObject* station = this->station();
    if (!m_queued || !replica)
    {
        return;
    }
    log_info(k_system, std::format("host customer {} leaves this game's register queue{}", m_basket.customer,
                                   minigame_active(station) ? " during a checkout" : ""));
    m_queued = false;
    leave_station(station, replica);
    if (station)
    {
        set_waiting(station, false);
        if (!minigame_active(station))
        {
            clear_basket(station);
        }
    }
    if (UObject* inventory = k_item_inventory.object(replica))
    {
        FunctionCall(inventory, STR("CleanInventory")).invoke();
    }
}

// The click only starts a checkout for the current user (the first queue slot), belt products are
// spawned for it and only scan if they still belong to it, and ending the checkout needs its task. The
// register's own 8 s queue reset is answered in restore_head, so a loss seen here came from something
// else. The first loss while waiting and the first during the checkout are logged.
void StagedCustomer::keep_at_head()
{
    UObject* station = this->station();
    if (!station)
    {
        return;
    }
    const bool checkout = minigame_active(station);
    UObject* replica = m_customers->replica(m_basket.customer); // a respawned replica is a new actor
    if (replica && queue_head(station) == replica)
    {
        return;
    }
    bool& logged = checkout ? m_logged_checkout : m_logged_wait;
    if (!replica)
    {
        if (!std::exchange(logged, true))
        {
            log_warn(k_system, std::format("register {} lost host customer {} {}, and its replica is gone",
                                           narrow(station->GetName()), m_basket.customer,
                                           checkout ? "during the checkout" : "while it waited"));
        }
        return;
    }
    if (!std::exchange(logged, true))
    {
        report_lost_head(station, replica, checkout);
    }
    if (!has_station_task(replica, station))
    {
        give_station_task(*m_classes, k_cash_task, replica, station);
    }
    put_at_head(station, replica);
    m_replica = FWeakObjectPtr(replica);
    if (const RawArray* spawned = k_spawned_actors.array(station))
    {
        for (std::int32_t i = 0; spawned->data && i < spawned->num; ++i)
        {
            k_owner_character.set(reinterpret_cast<UObject* const*>(spawned->data)[i], replica);
        }
    }
}

// ACashShop sets a looping 8 s timer on ResetQueue, which empties every queue slot and reruns each removed
// customer's StartTask. A real customer's GoToCash_C adds itself back inside that call, so the register
// never sees its queue empty. The replica's StartTask is blocked, so it is put back here, in the same call.
void StagedCustomer::restore_head(UObject* replica)
{
    UObject* station = this->station();
    if (!m_queued || !station || !replica || replica != m_customers->replica(m_basket.customer) ||
        queue_head(station) == replica)
    {
        return;
    }
    put_at_head(station, replica);
    if (!std::exchange(m_logged_reset, true) && log_on(core::LogCat::Checkout))
    {
        log_verbose(k_system, std::format("register {} reset its queue; host customer {} put straight back",
                                          narrow(station->GetName()), m_basket.customer));
    }
}

void StagedCustomer::check_belt()
{
    UObject* station = this->station();
    const auto since = station ? k_since_spawn.get(station) : std::nullopt;
    const auto gap = station ? k_max_gap.get(station) : std::nullopt;
    if (!since || !gap || !minigame_active(station))
    {
        m_belt.reset();
        return;
    }
    const std::int32_t left = products_left(station);
    const auto change = m_belt.update({left, *since, *gap});
    if (change == core::BeltStall::Change::Resumed)
    {
        log_info(k_system, std::format("the belt at register {} puts out products again", narrow(station->GetName())));
        return;
    }
    if (change != core::BeltStall::Change::Stalled && change != core::BeltStall::Change::StillStalled)
    {
        return;
    }
    std::int32_t landed_now = 0;
    const std::string waiting = land_products(station, landed_now);
    const SpawnPointReport points = clear_spawn_points(station, *m_items);
    if (change == core::BeltStall::Change::Stalled || landed_now > 0 || points.removed > 0)
    {
        log_warn(k_system,
                 std::format("no product came onto the belt at register {} for {:.1f} s of running belt, with {} "
                             "still to come; on the belt: {}; landed {} that never landed; current user {}; at the "
                             "spawn points: {}; removed {} loose product(s)",
                             narrow(station->GetName()), *since, left, waiting, landed_now,
                             current_user(station) == m_customers->replica(m_basket.customer) ? "the replica"
                                                                                              : "NOT the replica",
                             points.found, points.removed));
    }
}

void StagedCustomer::report_lost_head(UObject* station, UObject* replica, bool checkout)
{
    UObject* task = k_current_task.object(replica);
    log_warn(k_system,
             std::format("register {} lost host customer {} {}; queue [{}], replica {}, "
                         "its task {}, its target {}; putting it back",
                         narrow(station->GetName()), m_basket.customer,
                         checkout ? "during the checkout" : "while it waited", queue_text(station),
                         replica == m_replica.Get() ? "unchanged" : "respawned", task ? class_name(task) : "none",
                         k_target_actor.object(replica) == station ? "this register" : "other"));
}

void StagedCustomer::watch()
{
    UObject* station = this->station();
    if (!station || !log_on(core::LogCat::Checkout))
    {
        return;
    }
    std::string state = "no checkout";
    if (minigame_active(station))
    {
        UObject* user = current_user(station);
        const bool timer = k_timer_started.get(station).value_or(false);
        const RawArray* spawned = k_spawned_actors.array(station);
        std::int32_t belt = 0;
        std::int32_t owned = 0;
        for (std::int32_t i = 0; spawned && spawned->data && i < spawned->num; ++i)
        {
            UObject* item = reinterpret_cast<UObject* const*>(spawned->data)[i];
            if (item)
            {
                ++belt;
                owned += user && k_owner_character.object(item) == user ? 1 : 0;
            }
        }
        state = std::format(
            "checkout running, current user {} {}, belt {}, {} of {} belt products owned by the current "
            "user, to scan {}, on belt {}, scanned {}{}",
            user ? narrow(user->GetName()) : "none",
            user && user == m_replica.Get() ? "(the replica)" : "(NOT the replica)", timer ? "running" : "stopped",
            owned, belt, array_size(station, k_products_to_scan), array_size(station, k_products_on_belt),
            array_size(station, k_products_scanned), m_leaving ? ", host customer left" : "");
    }
    if (state != m_watched)
    {
        log_verbose(k_system, std::format("register {}: {}", narrow(station->GetName()), state));
        m_watched = std::move(state);
    }
}

void StagedCustomer::give_basket(UObject* replica)
{
    UObject* inventory = k_item_inventory.object(replica);
    if (!inventory)
    {
        return;
    }
    FunctionCall(inventory, STR("CleanInventory")).invoke();
    for (const auto& item : m_basket.items)
    {
        FunctionCall add(inventory, STR("AddSoftItem"));
        if (add.set<RawSoftPtr>("ItemSoftClass", soft_ptr(widen(item.item_class))) &&
            add.set<std::int32_t>("Quantity", item.amount) && add.set<bool>("IgnoreLimit", true))
        {
            add.invoke();
        }
    }
}

// Fills ProductsToScan with the host customer's basket and sets the product counter. Returns the item count.
// The array is reallocated and written at a fixed stride, so it is only touched once its entry layout checked out.
std::int32_t StagedCustomer::write_basket(UObject* station)
{
    RawArray* products = k_products_to_scan.array(station);
    if (!products || !GMalloc || !*GMalloc)
    {
        return 0;
    }
    std::vector<std::pair<UClass*, std::int32_t>> lines;
    for (const auto& item : m_basket.items)
    {
        if (UClass* cls = m_classes->load_class(item.item_class))
        {
            lines.emplace_back(cls, item.amount);
        }
    }
    const auto count = static_cast<std::int32_t>(lines.size());
    if (count == 0)
    {
        return 0;
    }
    if (products->max < count)
    {
        // The engine's own allocator, since the engine frees this array later.
        void* data =
            (*GMalloc)->Realloc(products->data, static_cast<std::size_t>(count) * k_products_to_scan.stride(), 8);
        if (!data)
        {
            return 0;
        }
        products->data = static_cast<std::uint8_t*>(data);
        products->max = count;
    }
    std::int32_t total = 0;
    for (std::int32_t i = 0; i < count; ++i)
    {
        std::uint8_t* entry = k_products_to_scan.entry(*products, i);
        *reinterpret_cast<UClass**>(entry) = lines[i].first;
        *reinterpret_cast<std::int32_t*>(entry + 0x8) = lines[i].second;
        *reinterpret_cast<std::int32_t*>(entry + 0xC) = 0;
        total += lines[i].second;
    }
    products->num = count;
    k_minigame_products.set(station, total);
    return total;
}

} // namespace gsscoop::game
