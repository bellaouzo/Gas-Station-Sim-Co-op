#include "StagedCustomer.h"

#include "CashRegister.h"
#include "game/customers/CustomerShare.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"
#include "StationQueue.h"

#include <format>
#include <Unreal/FMemory.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{

using namespace RC::Unreal;
using namespace cash;

StagedCustomer::StagedCustomer(core::CheckoutBasketMsg basket, EntityRegistry& entities, CustomerShare& customers,
                               ReplicaSpawner& classes)
    : m_basket(std::move(basket)), m_entities(&entities), m_customers(&customers), m_classes(&classes)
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
    leave_station(station, replica);
    if (station)
    {
        set_waiting(station, false);
        if (!minigame_active(station))
        {
            clear_basket(station);
        }
    }
    if (UObject* inventory = field_object(replica, STR("ItemInventory")))
    {
        FunctionCall(inventory, STR("CleanInventory")).invoke();
    }
    m_queued = false;
}

// The click only starts a checkout for the current user (the first queue slot), belt products are
// spawned for it and only scan if they still belong to it, and ending the checkout needs its task. Tests
// showed the game empties the queue every 8 s while it waits and every frame during the checkout, so it is
// put back each frame. The first loss while waiting and the first during the checkout are logged.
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
    if (auto* spawned = station->GetValuePtrByPropertyNameInChain<RawArray>(STR("SpawnedActors")))
    {
        for (std::int32_t i = 0; spawned->data && i < spawned->num; ++i)
        {
            set_object(reinterpret_cast<UObject* const*>(spawned->data)[i], STR("OwnerCharacter"), replica);
        }
    }
}

void StagedCustomer::report_lost_head(UObject* station, UObject* replica, bool checkout)
{
    UObject* task = field_object(replica, STR("CurrentActiveTask"));
    log_warn(k_system,
             std::format("register {} lost host customer {} {}; queue [{}], replica {}, "
                         "its task {}, its target {}; putting it back",
                         narrow(station->GetName()), m_basket.customer,
                         checkout ? "during the checkout" : "while it waited", queue_text(station),
                         replica == m_replica.Get() ? "unchanged" : "respawned", task ? class_name(task) : "none",
                         field_object(replica, STR("TargetActor")) == station ? "this register" : "other"));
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
        const auto* timer = station->GetValuePtrByPropertyNameInChain<bool>(STR("bTimerStarted"));
        const auto* spawned = station->GetValuePtrByPropertyNameInChain<RawArray>(STR("SpawnedActors"));
        std::int32_t belt = 0;
        std::int32_t owned = 0;
        for (std::int32_t i = 0; spawned && spawned->data && i < spawned->num; ++i)
        {
            UObject* item = reinterpret_cast<UObject* const*>(spawned->data)[i];
            if (item)
            {
                ++belt;
                owned += user && field_object(item, STR("OwnerCharacter")) == user ? 1 : 0;
            }
        }
        state =
            std::format("checkout running, current user {} {}, belt {}, {} of {} belt products owned by the current "
                        "user, to scan {}, on belt {}, scanned {}{}",
                        user ? narrow(user->GetName()) : "none",
                        user && user == m_replica.Get() ? "(the replica)" : "(NOT the replica)",
                        timer && *timer ? "running" : "stopped", owned, belt,
                        array_size(station, STR("ProductsToScan")), array_size(station, STR("ProductsOnBelt")),
                        array_size(station, STR("ProductsAlreadyScanned")), m_leaving ? ", host customer left" : "");
    }
    if (state != m_watched)
    {
        log_verbose(k_system, std::format("register {}: {}", narrow(station->GetName()), state));
        m_watched = std::move(state);
    }
}

void StagedCustomer::give_basket(UObject* replica)
{
    UObject* inventory = field_object(replica, STR("ItemInventory"));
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
std::int32_t StagedCustomer::write_basket(UObject* station)
{
    auto* products = station->GetValuePtrByPropertyNameInChain<RawArray>(STR("ProductsToScan"));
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
        void* data = (*GMalloc)->Realloc(products->data, static_cast<std::size_t>(count) * k_product_size, 8);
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
        std::uint8_t* entry = products->data + static_cast<std::size_t>(i) * k_product_size;
        *reinterpret_cast<UClass**>(entry) = lines[i].first;
        *reinterpret_cast<std::int32_t*>(entry + 0x8) = lines[i].second;
        *reinterpret_cast<std::int32_t*>(entry + 0xC) = 0;
        total += lines[i].second;
    }
    products->num = count;
    set_int(station, STR("CurrentMinigameProducts"), total);
    return total;
}

} // namespace gsscoop::game
