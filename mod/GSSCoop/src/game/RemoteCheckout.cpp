#include "RemoteCheckout.h"

#include "CustomerShare.h"
#include "EntityRegistry.h"
#include "FunctionCall.h"
#include "HookRegistry.h"
#include "Log.h"
#include "RawTypes.h"

#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <format>
#include <string>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "checkout";
constexpr const char* k_put_products = "/Script/GSS2.CashShop:PutProductByCustomer";
constexpr const char* k_task_result = "/Game/Blueprints/AICharacters/AIHumanBase_BP.AIHumanBase_BP_C:Task Result";
constexpr const char* k_cash_task = "/Game/Blueprints/AI/Humans/Task/GoToCash.GoToCash_C";
constexpr const char* k_cash_task_name = "GoToCash_C";
constexpr std::uint8_t k_shop_customer_served = 0;  // ERenown_Reasons::SHOP_CUSTOMER_SERVED
constexpr std::uint8_t k_task_ignore = 2;           // ETaskResult::TaskIgnore

// ACashShop.ProductsToScan is TArray<FCashShopProduct>: UClass* ProductClass, int32 ItemAmount, int32 scanned.
constexpr std::size_t k_product_size = 0x10;
constexpr std::size_t k_product_amount = 0x8;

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

} // namespace

void RemoteCheckout::install(HookRegistry& hooks)
{
    hooks.post(k_put_products, k_system, [this](HookCall& call) {
        on_products_put(call.self(), call.get<UObject*>("AICharacterBase").value_or(nullptr));
    });
    hooks.block(k_task_result, k_system, [this](HookCall& call) { return on_task_result(call); });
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
    m_sent.clear();
    m_outgoing.clear();
    m_reported.clear();
    m_running = false;
}

void RemoteCheckout::tick(core::Session& session)
{
    if (!m_running)
    {
        return;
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
    for (auto& [station, s] : m_staged)
    {
        if (!s.queued && !s.failed)
        {
            stage(s);
        }
    }
}

void RemoteCheckout::on_join(core::Session& session, core::PlayerId id)
{
    for (const auto& [station, basket] : m_sent)
    {
        session.send_to_player(id, basket);
    }
}

// Host: a customer reached the counter and its basket is on the register.
void RemoteCheckout::on_products_put(UObject* station, UObject* pawn)
{
    if (!m_running || m_role != core::Role::Host || !station || !pawn)
    {
        return;
    }
    core::CheckoutBasketMsg basket{m_entities->id_of(station), m_customers->customer_id(pawn), {}};
    if (basket.station == core::k_no_entity || basket.customer == core::k_no_entity)
    {
        return;
    }
    if (const auto* products = station->GetValuePtrByPropertyNameInChain<RawArray>(STR("ProductsToScan")))
    {
        for (std::int32_t i = 0; i < products->num && products->data; ++i)
        {
            const std::uint8_t* entry = products->data + i * k_product_size;
            auto* cls = *reinterpret_cast<UClass* const*>(entry);
            const auto amount = *reinterpret_cast<const std::int32_t*>(entry + k_product_amount);
            if (cls && amount > 0)
            {
                basket.items.push_back({narrow(cls->GetPathName()), amount});
            }
        }
    }
    const auto it = m_sent.find(basket.station);
    if (it != m_sent.end() && it->second.customer == basket.customer)
    {
        return;  // the queue refresh puts the same basket again every 8 s
    }
    log_verbose(k_system, std::format("customer {} is at register {} with {} product lines", basket.customer,
                                      basket.station, basket.items.size()));
    m_sent[basket.station] = basket;
    m_outgoing.push_back(std::move(basket));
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
    give_basket(replica, s.basket);
    const bool queued = call_with_actor(station, STR("AddToQueue"), "AICharacterBase", replica);
    const bool shown = call_with_actor(station, STR("PutProductByCustomer"), "AICharacterBase", replica);
    s.replica = FWeakObjectPtr(replica);
    s.queued = true;
    m_reported.erase(s.basket.customer);
    log_info(k_system, std::format("host customer {} is at register {} with {} product lines{}", s.basket.customer,
                                   narrow(station->GetName()), s.basket.items.size(),
                                   queued && shown ? "" : " (queue or basket call failed)"));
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
    if (station)
    {
        FunctionCall leave(station, STR("LeaveQueue"));
        if (leave.set<UObject*>("AICharacter", replica) && leave.set<std::uint8_t>("TaskState", k_task_ignore) &&
            leave.set<bool>("ForceLeave", true))
        {
            leave.invoke();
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
