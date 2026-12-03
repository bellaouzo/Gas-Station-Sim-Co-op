#include "CheckoutHost.h"

#include "CashRegister.h"
#include "StationQueue.h"
#include "game/customers/CustomerActors.h"
#include "game/customers/CustomerShare.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"

#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>

#include <format>
#include <string>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;
using namespace cash;

constexpr double k_poll_interval = 0.5;
constexpr double k_basket_wait = 15.0;  // seconds a customer may stand next in line before its own inventory is used
constexpr std::uint8_t k_shop_customer_served = 0;  // ERenown_Reasons::SHOP_CUSTOMER_SERVED
constexpr std::uint8_t k_fuel_customer_served = 1;  // ERenown_Reasons::FUEL_CUSTOMER_SERVED

} // namespace

void CheckoutHost::start(EntityRegistry& entities, CustomerShare& customers)
{
    detach();
    m_entities = &entities;
    m_customers = &customers;
    m_running = true;
}

void CheckoutHost::detach()
{
    m_sent.clear();
    m_waiting_since.clear();
    m_served.clear();
    m_next_poll = 0.0;
    m_running = false;
}

void CheckoutHost::tick(double now, std::vector<core::Message>& out)
{
    if (m_running && now >= m_next_poll)
    {
        m_next_poll = now + k_poll_interval;
        poll_registers(now, out);
    }
}

void CheckoutHost::on_join(core::Session& session, core::PlayerId id) const
{
    for (const auto& [station, basket] : m_sent)
    {
        session.send_to_player(id, basket);
    }
}

// Who each register is serving next. Polled, so customers already at the counter when the session
// starts or a player joins are covered too.
void CheckoutHost::poll_registers(double now, std::vector<core::Message>& out)
{
    for (const auto& [station, obj] : registers(*m_entities))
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
        out.push_back(std::move(basket));
    }
}

// Pay and finish the customer the way the register or the pump would have.
void CheckoutHost::on_result(core::PlayerId from, const core::CheckoutResultMsg& result)
{
    if (!m_running)
    {
        return;
    }
    UObject* pawn = m_customers->host_customer(result.customer);
    UObject* station = m_entities->actor(result.station);
    UObject* task = field_object(pawn, STR("CurrentActiveTask"));
    const std::string task_name = task ? class_name(task) : "";
    const bool fuel = task_name == k_fuel_task_name;
    if (!pawn || !station || (task_name != k_cash_task_name && !fuel) ||
        field_object(pawn, STR("TargetActor")) != station)
    {
        log_warn(k_system, std::format("player {} finished customer {}, but it is no longer at station {}; ignored",
                                       from, result.customer, result.station));
        return;
    }
    // Paying twice is worse than a lost result. A client's puppet as the assistant is fine.
    if (const Assistant by = assistant_of(task); by == Assistant::LocalPlayer || by == Assistant::Employee)
    {
        log_warn(k_system, std::format("player {} finished customer {}, but {} is serving it; ignored", from,
                                       result.customer, by == Assistant::Employee ? "an employee" : "the host"));
        return;
    }
    FunctionCall finished(pawn, STR("OnFinishedTask"));
    const bool paid = finished.set<UObject*>("FinishedTaskClass", task->GetClassPrivate()) &&
                      finished.set<std::uint8_t>("RenownReason", fuel ? k_fuel_customer_served : k_shop_customer_served) &&
                      finished.set<std::uint8_t>("TaskResult", result.result) &&
                      finished.set<float>("TotalMoney", result.money) && finished.invoke();
    FunctionCall finish(task, STR("FinishBeginTask"));
    const bool done = finish.set<std::uint8_t>("TaskState", result.result) && finish.invoke();
    if (!fuel)
    {
        m_sent.erase(result.station);
        m_served.insert(result.customer);
        // No checkout ran here, so the served customer's products are still listed; the next customer's
        // basket must not be read from them.
        clear_basket(station);
    }
    log_info(k_system, std::format("player {} {} customer {}: {}, {:.2f}{}", from, fuel ? "fuelled" : "served",
                                   result.customer, result_text(result.result), result.money,
                                   paid && done ? "" : " (could not finish it on the host)"));
}

} // namespace gsscoop::game
