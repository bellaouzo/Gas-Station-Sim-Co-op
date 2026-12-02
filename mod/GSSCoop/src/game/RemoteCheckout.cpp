#include "RemoteCheckout.h"

#include "CustomerShare.h"
#include "EntityRegistry.h"
#include "FunctionCall.h"
#include "HookRegistry.h"
#include "Log.h"
#include "RawTypes.h"
#include "WarehouseShare.h"

#include <Unreal/FMemory.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <format>
#include <string>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "checkout";
constexpr double k_poll_interval = 0.5;
constexpr double k_basket_wait = 15.0;  // seconds a customer may stand next in line before its own inventory is used
constexpr const char* k_task_result = "/Game/Blueprints/AICharacters/AIHumanBase_BP.AIHumanBase_BP_C:Task Result";
constexpr const char* k_cash_task = "/Game/Blueprints/AI/Humans/Task/GoToCash.GoToCash_C";
constexpr const char* k_cash_task_name = "GoToCash_C";
constexpr const char* k_register_click = "/Game/Blueprints/Buildings/CashShop_BP.CashShop_BP_C:SimpleInteraction";
// The register's "can the player use me" check asks this about the player and the customer in line.
// It refuses a replica (no AI controller), which shows "You can't use it right now".
constexpr const char* k_can_interact = "/Game/Blueprints/Buildings/CashShop_BP.CashShop_BP_C:CanBeInteractable";
constexpr const char* k_allow_customer = "/Script/GSS2.GSSFunctionLibrary:HasAllowPlayerAndCustomer";
// The register task's reactions (thanks or anger). A replica gets the host customer's reaction instead.
// The register task's start. The game reruns it every 8 s for queued customers, and on a replica it adds
// the basket to the register's product counter again each time.
constexpr const char* k_task_start = "/Game/Blueprints/AI/Humans/Task/GoToCash.GoToCash_C:StartTask";
constexpr const char* k_task_reactions[] = {"/Game/Blueprints/AI/Humans/Task/GoToCash.GoToCash_C:OnTaskSuccess",
                                            "/Game/Blueprints/AI/Humans/Task/GoToCash.GoToCash_C:OnTaskFailure"};
constexpr std::uint8_t k_shop_customer_served = 0;  // ERenown_Reasons::SHOP_CUSTOMER_SERVED
constexpr std::uint8_t k_task_ignore = 2;           // ETaskResult::TaskIgnore

const char* result_text(std::uint8_t result)
{
    return result == 0 ? "success" : result == 1 ? "failed" : "ignored";
}

void set_object(UObject* obj, const wchar_t* field, UObject* value)
{
    if (auto** p = obj ? obj->GetValuePtrByPropertyNameInChain<UObject*>(field) : nullptr)
    {
        *p = value;
    }
}

void set_waiting(UObject* station, bool waiting)
{
    FunctionCall call(station, STR("SetCustomerWaitingToBeServed"));
    if (call.set<bool>("bNewValue", waiting))
    {
        call.invoke();
    }
}

// ACashShop's basket arrays are TArray<FCashShopProduct>: UClass* ProductClass, int32 ItemAmount, int32 scanned.
constexpr std::size_t k_product_size = 0x10;
// AInteractableActor.Waypoints is TArray<FWayPoint>: AAICharacterBase* AICharacterBase, UArrowComponent* ArrowComponent.
constexpr std::size_t k_waypoint_size = 0x10;
constexpr const wchar_t* k_basket_arrays[] = {STR("ProductsToScan"), STR("ProductsOnBelt"), STR("ProductsAlreadyScanned")};
constexpr const wchar_t* k_basket_counters[] = {STR("CurrentMinigameProducts"), STR("CurrentMinigameScannedProducts"),
                                                STR("CurrentMinigameFailedProducts")};

void set_int(UObject* obj, const wchar_t* field, std::int32_t value)
{
    if (auto* p = obj->GetValuePtrByPropertyNameInChain<std::int32_t>(field))
    {
        *p = value;
    }
}

// Empties the basket a checkout works from. The entries hold no owned memory, so dropping them is enough.
void clear_basket(UObject* station)
{
    for (const auto* field : k_basket_arrays)
    {
        if (auto* a = station->GetValuePtrByPropertyNameInChain<RawArray>(field))
        {
            a->num = 0;
        }
    }
    for (const auto* field : k_basket_counters)
    {
        set_int(station, field, 0);
    }
}

bool minigame_active(UObject* station)
{
    const auto* busy = station ? station->GetValuePtrByPropertyNameInChain<bool>(STR("bMinigameActive")) : nullptr;
    return busy && *busy;
}

UObject* current_user(UObject* station)
{
    FunctionCall user(station, STR("GetCurrentUser"));
    return user.invoke() ? user.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
}

std::int32_t array_size(UObject* obj, const wchar_t* field)
{
    const auto* a = obj ? obj->GetValuePtrByPropertyNameInChain<RawArray>(field) : nullptr;
    return a ? a->num : -1;
}

std::int32_t int_field(UObject* obj, const wchar_t* field)
{
    const auto* v = obj ? obj->GetValuePtrByPropertyNameInChain<std::int32_t>(field) : nullptr;
    return v ? *v : -1;
}

std::int32_t carried(UObject* pawn)
{
    std::int32_t total = 0;
    for (const auto& [item, amount] : inventory_counts(field_object(pawn, STR("ItemInventory"))))
    {
        total += amount;
    }
    return total;
}

// Everything the register keeps about a checkout, to see what a finished one leaves behind.
std::string register_state(UObject* station, UObject* replica)
{
    const auto* active = station->GetValuePtrByPropertyNameInChain<bool>(STR("bMinigameActive"));
    UObject* started = field_object(station, STR("StartedMiniGameCharacter"));
    return std::format("to scan {}, on belt {}, scanned {}, in bag {}, belt actors {}, basket box {}, counters {}/{}/{}, "
                       "minigame {}, started with {}, replica carries {}",
                       array_size(station, STR("ProductsToScan")), array_size(station, STR("ProductsOnBelt")),
                       array_size(station, STR("ProductsAlreadyScanned")), array_size(station, STR("ProductsInBag")),
                       array_size(station, STR("SpawnedActors")),
                       carried(field_object(station, STR("CashBasket"))),
                       int_field(station, STR("CurrentMinigameProducts")),
                       int_field(station, STR("CurrentMinigameScannedProducts")),
                       int_field(station, STR("CurrentMinigameFailedProducts")), active && *active ? "on" : "off",
                       started ? narrow(started->GetName()) : "none", replica ? carried(replica) : -1);
}

bool call_with_actor(UObject* self, const wchar_t* function, const char* param, UObject* actor)
{
    FunctionCall call(self, function);
    return call.set<UObject*>(param, actor) && call.invoke();
}

std::string class_name(UObject* obj)
{
    auto* cls = obj ? obj->GetClassPrivate() : nullptr;
    return cls ? narrow(cls->GetName()) : std::string{};
}

// What the register lists once the customer has put its products down: the same basket a local
// checkout would scan.
std::vector<core::BasketItem> register_lines(UObject* station)
{
    std::vector<core::BasketItem> items;
    const auto* products = station->GetValuePtrByPropertyNameInChain<RawArray>(STR("ProductsToScan"));
    for (std::int32_t i = 0; products && products->data && i < products->num; ++i)
    {
        const std::uint8_t* entry = products->data + static_cast<std::size_t>(i) * k_product_size;
        auto* cls = *reinterpret_cast<UClass* const*>(entry);
        const auto amount = *reinterpret_cast<const std::int32_t*>(entry + 0x8);
        if (cls && amount > 0)
        {
            items.push_back({narrow(cls->GetPathName()), amount});
        }
    }
    return items;
}

// What the customer carries. A first test read twice the register's count from it, so it is only the fallback.
std::vector<core::BasketItem> inventory_lines(UObject* pawn)
{
    std::vector<core::BasketItem> items;
    for (const auto& [item, amount] : inventory_counts(field_object(pawn, STR("ItemInventory"))))
    {
        items.push_back({item, amount});
    }
    return items;
}

std::string describe(const std::vector<core::BasketItem>& items)
{
    std::string out;
    std::int32_t total = 0;
    for (const auto& item : items)
    {
        out += std::format("{}{} x{}", out.empty() ? "" : ", ", short_class_name(item.item_class), item.amount);
        total += item.amount;
    }
    return std::format("{} items ({})", total, out.empty() ? "none" : out);
}

} // namespace

void RemoteCheckout::install(HookRegistry& hooks)
{
    hooks.pre(k_register_click, k_system, [this](HookCall& call) { log_register(call.self(), "clicked"); });
    hooks.pre(k_can_interact, k_system, [this](HookCall& call) { m_allowing = staged_at(call.self()); });
    hooks.post(k_can_interact, k_system, [this](HookCall&) { m_allowing = core::k_no_entity; });
    hooks.post(k_allow_customer, k_system, [this](HookCall& call) {
        if (m_allowing != core::k_no_entity && call.set_return(true) && m_allow_logged.insert(m_allowing).second)
        {
            log_info(k_system, std::format("the register may serve host customer {}", m_allowing));
        }
    });
    hooks.block(k_task_result, k_system, [this](HookCall& call) { return on_task_result(call); });
    hooks.block(k_task_start, k_system, [this](HookCall& call) {
        return m_running && m_role == core::Role::Client &&
               m_customers->replica_id(field_object(call.self(), STR("AICharacterBase"))) != core::k_no_entity;
    });
    for (const char* path : k_task_reactions)
    {
        hooks.block(path, k_system, [this](HookCall& call) {
            return m_running && m_role == core::Role::Client &&
                   m_customers->replica_id(field_object(call.self(), STR("AICharacterBase"))) != core::k_no_entity;
        });
    }
}

void RemoteCheckout::start(core::Role role, EntityRegistry& entities, CustomerShare& customers)
{
    stop();
    m_role = role;
    m_entities = &entities;
    m_customers = &customers;
    m_running = true;
}

void RemoteCheckout::stop()
{
    for (auto& [station, s] : m_staged)
    {
        unstage(s);
    }
    detach();
}

void RemoteCheckout::detach()
{
    m_staged.clear();
    m_pending.clear();
    m_sent.clear();
    m_outgoing.clear();
    m_reported.clear();
    m_waiting_since.clear();
    m_allow_logged.clear();
    m_served.clear();
    m_allowing = core::k_no_entity;
    m_registers_reset = false;
    m_next_poll = 0.0;
    m_running = false;
}

void RemoteCheckout::tick(core::Session& session, double now)
{
    if (!m_running)
    {
        return;
    }
    if (m_role == core::Role::Host && now >= m_next_poll)
    {
        m_next_poll = now + k_poll_interval;
        poll_registers(now);
    }
    if (m_role == core::Role::Client && !m_registers_reset && m_customers->showing_replicas())
    {
        reset_registers();
    }
    for (const auto& msg : m_outgoing)
    {
        if (m_role == core::Role::Host)
        {
            session.broadcast(msg);
        }
        else
        {
            session.send_to_host(msg);
        }
    }
    m_outgoing.clear();
    if (m_role != core::Role::Client)
    {
        return;
    }
    // Leaving the queue mid-checkout makes every scan fail (see watch_checkout), so a replica that
    // should go, or a register with a new host customer, waits until the checkout ends.
    for (auto it = m_staged.begin(); it != m_staged.end();)
    {
        if (it->second.leaving && !minigame_active(m_entities->actor(it->first)))
        {
            unstage(it->second);
            it = m_staged.erase(it);
        }
        else
        {
            ++it;
        }
    }
    for (auto it = m_pending.begin(); it != m_pending.end();)
    {
        if (!minigame_active(m_entities->actor(it->first)))
        {
            const auto basket = it->second;
            it = m_pending.erase(it);
            on_basket(basket);
        }
        else
        {
            ++it;
        }
    }
    for (auto& [station, s] : m_staged)
    {
        if (!s.queued && !s.failed)
        {
            stage(s);
            continue;
        }
        if (s.queued)
        {
            keep_at_head(s);
        }
        if (s.queued && now >= m_next_watch)
        {
            watch_checkout(s);
        }
    }
    if (now >= m_next_watch)
    {
        m_next_watch = now + k_poll_interval;
    }
}

// Client: during a checkout the replica must stay the register's current user (the first queue slot):
// belt products are spawned for the current user, only scan if they still belong to it, and ending the
// checkout needs its task. A test showed the slot emptied right after the click, so it is put back each
// frame, and the first time per checkout the log says what was found.
void RemoteCheckout::keep_at_head(Staged& s)
{
    UObject* station = m_entities->actor(s.basket.station);
    if (!minigame_active(station))
    {
        s.repaired = false;
        return;
    }
    auto* slots = station->GetValuePtrByPropertyNameInChain<RawArray>(STR("Waypoints"));
    UObject* replica = m_customers->replica(s.basket.customer);  // a respawned replica is a new actor
    UObject* head = slots && slots->data && slots->num > 0 ? *reinterpret_cast<UObject**>(slots->data) : nullptr;
    if (!slots || (replica && head == replica))
    {
        return;
    }
    if (!replica)
    {
        if (!std::exchange(s.repaired, true))
        {
            log_warn(k_system, std::format("register {} lost host customer {} during the checkout, and its replica "
                                           "is gone", narrow(station->GetName()), s.basket.customer));
        }
        return;
    }
    if (!s.repaired)
    {
        std::string queue;
        for (std::int32_t i = 0; slots->data && i < slots->num; ++i)
        {
            UObject* c = *reinterpret_cast<UObject**>(slots->data + static_cast<std::size_t>(i) * k_waypoint_size);
            queue += std::format("{}{}", i ? ", " : "", c ? narrow(c->GetName()) : "empty");
        }
        UObject* task = field_object(replica, STR("CurrentActiveTask"));
        log_warn(k_system, std::format("register {} lost host customer {} during the checkout; queue [{}], replica {}, "
                                       "its task {}, its target {}; putting it back",
                                       narrow(station->GetName()), s.basket.customer, queue,
                                       replica == s.replica.Get() ? "unchanged" : "respawned",
                                       task ? class_name(task) : "none",
                                       field_object(replica, STR("TargetActor")) == station ? "this register" : "other"));
        s.repaired = true;
    }
    if (field_object(replica, STR("CurrentActiveTask")) == nullptr || field_object(replica, STR("TargetActor")) != station)
    {
        give_task(replica, station);
    }
    if (slots->num > 0)
    {
        *reinterpret_cast<UObject**>(slots->data) = replica;
    }
    else
    {
        call_with_actor(station, STR("AddToQueue"), "AICharacterBase", replica);
    }
    s.replica = FWeakObjectPtr(replica);
    if (auto* spawned = station->GetValuePtrByPropertyNameInChain<RawArray>(STR("SpawnedActors")))
    {
        for (std::int32_t i = 0; spawned->data && i < spawned->num; ++i)
        {
            set_object(reinterpret_cast<UObject* const*>(spawned->data)[i], STR("OwnerCharacter"), replica);
        }
    }
}

// Client: logs the checkout's state each time it changes.
void RemoteCheckout::watch_checkout(Staged& s)
{
    UObject* station = m_entities->actor(s.basket.station);
    if (!station)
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
        state = std::format("checkout running, current user {} {}, belt {}, {} of {} belt products owned by the current "
                            "user, to scan {}, on belt {}, scanned {}{}",
                            user ? narrow(user->GetName()) : "none",
                            user && user == s.replica.Get() ? "(the replica)" : "(NOT the replica)",
                            timer && *timer ? "running" : "stopped", owned, belt,
                            array_size(station, STR("ProductsToScan")), array_size(station, STR("ProductsOnBelt")),
                            array_size(station, STR("ProductsAlreadyScanned")), s.leaving ? ", host customer left" : "");
    }
    if (state != s.watched)
    {
        log_info(k_system, std::format("register {}: {}", narrow(station->GetName()), state));
        s.watched = std::move(state);
    }
}

core::NetId RemoteCheckout::staged_at(UObject* station) const
{
    if (!m_running || m_role != core::Role::Client || !station)
    {
        return core::k_no_entity;
    }
    for (const auto& [id, s] : m_staged)
    {
        // Starting a checkout on an empty basket crashed the game once, so never allow that.
        if (s.queued && m_entities->actor(id) == station && array_size(station, STR("ProductsToScan")) > 0)
        {
            return s.basket.customer;
        }
    }
    return core::k_no_entity;
}

void RemoteCheckout::on_join(core::Session& session, core::PlayerId id)
{
    for (const auto& [station, basket] : m_sent)
    {
        session.send_to_player(id, basket);
    }
}

std::vector<std::pair<core::NetId, UObject*>> RemoteCheckout::registers()
{
    if (!m_register_class)
    {
        m_register_class = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, STR("/Script/GSS2.CashShop"));
    }
    std::vector<std::pair<core::NetId, UObject*>> out;
    for (const core::NetId id : m_entities->ids())
    {
        UObject* obj = m_entities->actor(id);
        if (obj && m_register_class && obj->IsA(static_cast<UClass*>(m_register_class)))
        {
            out.emplace_back(id, obj);
        }
    }
    return out;
}

// Host: who each register is serving next. Polled, so customers already at the counter when the
// session starts or a player joins are covered too.
void RemoteCheckout::poll_registers(double now)
{
    for (const auto& [station, obj] : registers())
    {
        FunctionCall user(obj, STR("GetCurrentUser"));
        UObject* pawn = user.invoke() ? user.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
        const core::NetId customer = m_customers->customer_id(pawn);
        const auto it = m_sent.find(station);
        if (customer == core::k_no_entity)
        {
            if (it != m_sent.end())
            {
                m_sent.erase(it);
            }
            continue;
        }
        if ((it != m_sent.end() && it->second.customer == customer) || m_served.contains(customer))
        {
            continue;  // already sent, or a client just served it and it hasn't left the counter yet
        }
        // Wait for the customer to put its products down; fall back to what it carries if that never shows.
        const double since = m_waiting_since.try_emplace(customer, now).first->second;
        core::CheckoutBasketMsg basket{station, customer, register_lines(obj)};
        const bool fallback = basket.items.empty() && now - since >= k_basket_wait;
        if (fallback)
        {
            basket.items = inventory_lines(pawn);
        }
        if (basket.items.empty())
        {
            continue;
        }
        log_info(k_system, std::format("customer {} is next at register {}: {} from the {}; it carries {}", customer,
                                       station, describe(basket.items), fallback ? "customer" : "register",
                                       describe(inventory_lines(pawn))));
        m_waiting_since.erase(customer);
        m_sent[station] = basket;
        m_outgoing.push_back(std::move(basket));
    }
}


// Client: its own customers were removed when it joined, but its registers may still think one waits.
void RemoteCheckout::reset_registers()
{
    const auto found = registers();
    if (found.empty())
    {
        return;  // not matched to the host's entities yet
    }
    for (const auto& [station, obj] : found)
    {
        FunctionCall(obj, STR("ResetQueue")).invoke();
        set_waiting(obj, false);
        clear_basket(obj);  // the removed customer's products are still listed
    }
    m_registers_reset = true;
    log_info(k_system, std::format("cleared {} register queue(s) left by this game's own customers", found.size()));
}

// Host: pay and finish the customer the way the register would have.
void RemoteCheckout::on_result(core::PlayerId from, const core::CheckoutResultMsg& result)
{
    if (!m_running || m_role != core::Role::Host)
    {
        return;
    }
    UObject* pawn = m_customers->host_customer(result.customer);
    UObject* station = m_entities->actor(result.station);
    UObject* task = field_object(pawn, STR("CurrentActiveTask"));
    if (!pawn || !station || class_name(task) != k_cash_task_name || field_object(pawn, STR("TargetActor")) != station)
    {
        log_warn(k_system, std::format("player {} finished customer {}, but it is no longer at register {}; ignored",
                                       from, result.customer, result.station));
        return;
    }
    if (field_object(task, STR("Assistant")))
    {
        log_warn(k_system, std::format("player {} finished customer {}, but the host is serving it; ignored", from,
                                       result.customer));
        return;
    }
    FunctionCall finished(pawn, STR("OnFinishedTask"));
    const bool paid = finished.set<UObject*>("FinishedTaskClass", task->GetClassPrivate()) &&
                      finished.set<std::uint8_t>("RenownReason", k_shop_customer_served) &&
                      finished.set<std::uint8_t>("TaskResult", result.result) &&
                      finished.set<float>("TotalMoney", result.money) && finished.invoke();
    FunctionCall finish(task, STR("FinishBeginTask"));
    const bool done = finish.set<std::uint8_t>("TaskState", result.result) && finish.invoke();
    m_sent.erase(result.station);
    m_served.insert(result.customer);
    // No checkout ran here, so the served customer's products are still listed; the next customer's
    // basket must not be read from them.
    clear_basket(station);
    log_info(k_system, std::format("player {} served customer {}: {}, {:.2f}{}", from, result.customer,
                                   result_text(result.result), result.money,
                                   paid && done ? "" : " (could not finish it on the host)"));
}

void RemoteCheckout::on_basket(const core::CheckoutBasketMsg& basket)
{
    if (!m_running || m_role != core::Role::Client || !m_customers->showing_replicas())
    {
        return;
    }
    auto it = m_staged.find(basket.station);
    if (it != m_staged.end())
    {
        if (it->second.basket.customer == basket.customer)
        {
            return;
        }
        if (minigame_active(m_entities->actor(basket.station)))
        {
            m_pending[basket.station] = basket;  // after this checkout
            return;
        }
        unstage(it->second);
        m_staged.erase(it);
    }
    m_staged[basket.station].basket = basket;
}

void RemoteCheckout::on_task(const core::CustomerTaskMsg& task)
{
    for (auto it = m_staged.begin(); it != m_staged.end();)
    {
        const bool still_paying = task.task == k_cash_task_name && task.target == it->first;
        if (it->second.basket.customer == task.id && !still_paying)
        {
            if (it->second.queued && minigame_active(m_entities->actor(it->first)))
            {
                it->second.leaving = true;  // tick() unstages it once the checkout ends
                ++it;
                continue;
            }
            unstage(it->second);
            it = m_staged.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void RemoteCheckout::on_customer_gone(core::NetId id)
{
    on_task(core::CustomerTaskMsg{id, "None", core::k_no_entity, core::k_no_player, k_task_ignore});
    // The replica is destroyed next, so a checkout in progress can't keep it.
    for (auto it = m_staged.begin(); it != m_staged.end();)
    {
        if (it->second.basket.customer == id)
        {
            unstage(it->second);
            it = m_staged.erase(it);
        }
        else
        {
            ++it;
        }
    }
    m_reported.erase(id);
}

// Client: a replica must never pay locally. If it was checked out here, the host settles it instead.
bool RemoteCheckout::on_task_result(HookCall& call)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return false;
    }
    const core::NetId id = m_customers->replica_id(call.self());
    if (id == core::k_no_entity)
    {
        return false;  // the client's own customer
    }
    for (const auto& [station, s] : m_staged)
    {
        if (s.basket.customer == id && m_reported.insert(id).second)
        {
            core::CheckoutResultMsg msg{station, id, call.get<std::uint8_t>("TaskResult").value_or(k_task_ignore),
                                        call.get<float>("money").value_or(0.f)};
            if (msg.money < 0.f || msg.money > core::k_max_checkout_money)
            {
                msg.money = 0.f;
            }
            log_info(k_system, std::format("checked out host customer {}: {}, {:.2f}; the host pays", id,
                                           result_text(msg.result), msg.money));
            if (UObject* obj = m_entities->actor(station))
            {
                log_info(k_system, "register at the end: " + register_state(obj, call.self()));
            }
            m_outgoing.push_back(msg);
        }
    }
    return true;
}

// Client: make the replica a queued customer of this register, like GoToCash_C does for a real one.
void RemoteCheckout::stage(Staged& s)
{
    UObject* station = m_entities->actor(s.basket.station);
    UObject* replica = m_customers->replica(s.basket.customer);
    if (!station || !replica)
    {
        return;  // not spawned yet
    }
    const auto* busy = station->GetValuePtrByPropertyNameInChain<bool>(STR("bMinigameActive"));
    if (busy && *busy)
    {
        return;  // this player is still checking someone out
    }
    if (!give_task(replica, station))
    {
        s.failed = true;
        log_warn(k_system, std::format("can't give customer {} a register task; it can't be served here",
                                       s.basket.customer));
        return;
    }
    log_info(k_system, "register before staging: " + register_state(station, replica));
    give_basket(replica, s.basket);
    // Written directly rather than with ShowProducts, which merges the customer's inventory into
    // ProductsToScan but skips product classes that aren't loaded yet. Calling both doubled the basket.
    clear_basket(station);
    if (write_basket(station, s.basket) == 0)
    {
        s.failed = true;
        log_warn(k_system, std::format("none of customer {}'s products could be loaded; it can't be served here",
                                       s.basket.customer));
        return;
    }
    const bool queued = call_with_actor(station, STR("AddToQueue"), "AICharacterBase", replica);
    set_waiting(station, true);
    s.replica = FWeakObjectPtr(replica);
    s.queued = true;
    m_reported.erase(s.basket.customer);
    log_info(k_system, std::format("host customer {} is at register {} with {}{}", s.basket.customer,
                                   narrow(station->GetName()), describe(s.basket.items),
                                   queued ? "" : " (AddToQueue failed)"));
    log_register(station, "staged");
    log_info(k_system, "register after staging: " + register_state(station, replica));
}

// What the register thinks of its queue, to see why a checkout does or doesn't start.
void RemoteCheckout::log_register(UObject* station, const char* when)
{
    if (!m_running || m_role != core::Role::Client || !station)
    {
        return;
    }
    UObject* current = current_user(station);
    FunctionCall people(station, STR("GetNumPeopleInQueue"));
    const auto count = people.invoke() ? people.get<std::int32_t>("ReturnValue").value_or(-1) : -1;
    const auto* waiting = station->GetValuePtrByPropertyNameInChain<bool>(STR("bCustomerWaitingToBeServed"));
    const core::NetId id = m_customers->replica_id(current);
    log_info(k_system, std::format("register {} {}: current user {} (host customer {}), {} in queue, waiting {}, "
                                   "{} host customer(s) placed at registers here; {}",
                                   narrow(station->GetName()), when, current ? narrow(current->GetName()) : "none",
                                   id, count, waiting && *waiting ? "yes" : "no", m_staged.size(),
                                   register_state(station, current)));
}

// Fills ProductsToScan with the host customer's basket and sets the product counter. Returns the item count.
std::int32_t RemoteCheckout::write_basket(UObject* station, const core::CheckoutBasketMsg& basket)
{
    auto* products = station->GetValuePtrByPropertyNameInChain<RawArray>(STR("ProductsToScan"));
    if (!products || !GMalloc || !*GMalloc)
    {
        return 0;
    }
    std::vector<std::pair<UClass*, std::int32_t>> lines;
    for (const auto& item : basket.items)
    {
        if (UClass* cls = m_classes.load_class(item.item_class))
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

bool RemoteCheckout::give_task(UObject* replica, UObject* station)
{
    UClass* cls = m_classes.load_class(k_cash_task);
    UObject* statics =
        UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, STR("/Script/Engine.Default__GameplayStatics"));
    FunctionCall spawn(statics, STR("SpawnObject"));
    UObject* task = cls && spawn.set<UObject*>("ObjectClass", cls) && spawn.set<UObject*>("Outer", replica) &&
                            spawn.invoke()
                        ? spawn.get<UObject*>("ReturnValue").value_or(nullptr)
                        : nullptr;
    if (!task)
    {
        return false;
    }
    set_object(task, STR("AICharacterBase"), replica);
    call_with_actor(task, STR("SetTaskTargetActor"), "InActor", station);
    set_object(replica, STR("CurrentActiveTask"), task);
    set_object(replica, STR("TargetActor"), station);
    return true;
}

void RemoteCheckout::give_basket(UObject* replica, const core::CheckoutBasketMsg& basket)
{
    UObject* inventory = field_object(replica, STR("ItemInventory"));
    if (!inventory)
    {
        return;
    }
    FunctionCall(inventory, STR("CleanInventory")).invoke();
    for (const auto& item : basket.items)
    {
        FunctionCall add(inventory, STR("AddSoftItem"));
        if (add.set<RawSoftPtr>("ItemSoftClass", soft_ptr(widen(item.item_class))) &&
            add.set<std::int32_t>("Quantity", item.amount) && add.set<bool>("IgnoreLimit", true))
        {
            add.invoke();
        }
    }
}

void RemoteCheckout::unstage(Staged& s)
{
    UObject* replica = s.replica.Get();
    UObject* station = m_entities ? m_entities->actor(s.basket.station) : nullptr;
    if (!s.queued || !replica)
    {
        return;
    }
    log_info(k_system, std::format("host customer {} leaves this game's register queue{}", s.basket.customer,
                                   minigame_active(station) ? " during a checkout" : ""));
    if (station)
    {
        FunctionCall leave(station, STR("LeaveQueue"));
        if (leave.set<UObject*>("AICharacter", replica) && leave.set<std::uint8_t>("TaskState", k_task_ignore) &&
            leave.set<bool>("ForceLeave", true))
        {
            leave.invoke();
        }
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
    set_object(replica, STR("CurrentActiveTask"), nullptr);
    set_object(replica, STR("TargetActor"), nullptr);
    s.queued = false;
}

} // namespace gsscoop::game
