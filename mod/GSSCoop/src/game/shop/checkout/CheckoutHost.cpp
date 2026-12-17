#include "CheckoutHost.h"

#include "CashRegister.h"
#include "CheckoutLayout.h"
#include "core/DumpText.h"
#include "core/protocol/ActionMessages.h"
#include "core/sync/FuelTankSync.h"
#include "game/customers/CustomerActors.h"
#include "game/customers/CustomerShare.h"
#include "game/economy/StatCredit.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/players/PuppetManager.h"
#include "game/shop/FuelPriceShare.h"
#include "StationQueue.h"

#include <format>
#include <string>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;
using namespace cash;

constexpr double k_basket_wait = 15.0; // seconds a customer may stand next in line before its own inventory is used
constexpr std::uint8_t k_shop_customer_served = 0; // ERenown_Reasons::SHOP_CUSTOMER_SERVED
constexpr std::uint8_t k_fuel_customer_served = 1; // ERenown_Reasons::FUEL_CUSTOMER_SERVED
const Prop<std::uint8_t> k_fuel_type{L"FuelType"}; // AFuelStation, EFuelMagazine
// A customer reaching the counter calls these two in a row; the second fills the basket.
constexpr const char* k_basket_calls[] = {"/Script/GSS2.CashShop:PutProductByCustomer",
                                          "/Script/GSS2.CashShop:ShowProducts"};

// TaskBase:StartAssistant is how the register, the pump nozzle and the cashier employee mark a customer as
// being served; StopAssistant clears it.
bool set_assistant(UObject* task, UObject* character)
{
    FunctionCall call(task, character ? STR("StartAssistant") : STR("StopAssistant"));
    if (character && !call.set<UObject*>("Instaginator", character))
    {
        return false;
    }
    return call.invoke();
}

const char* serving_text(Assistant by)
{
    return by == Assistant::Employee ? "an employee" : "the host";
}

} // namespace

void CheckoutHost::install(HookRegistry& hooks)
{
    for (const char* path : k_basket_calls)
    {
        hooks.post(path, k_system, [this](HookCall&) { m_poll_now = true; });
    }
}

void CheckoutHost::start(EntityRegistry& entities, CustomerShare& customers, const PuppetManager& puppets)
{
    detach();
    m_entities = &entities;
    m_customers = &customers;
    m_puppets = &puppets;
    m_running = true;
}

void CheckoutHost::stop()
{
    if (m_running)
    {
        const auto claims = m_claims.all();
        for (const auto& [customer, c] : claims)
        {
            release(c.player, customer, "the session ended");
        }
    }
    detach();
}

void CheckoutHost::detach()
{
    m_sent.clear();
    m_waiting_since.clear();
    m_served.clear();
    m_claims.clear();
    m_claim_logged.clear();
    m_singletons.clear();
    m_poll.reset();
    m_poll_now = false;
    m_running = false;
}

void CheckoutHost::tick(double now, core::Outbox& out)
{
    m_now = now;
    if (!m_running)
    {
        return;
    }
    // A customer that just reached a counter is read now, without moving the regular poll.
    if (std::exchange(m_poll_now, false))
    {
        poll_registers(now, out);
    }
    else if (!m_poll.waiting(now))
    {
        m_poll.wait(now);
        poll_registers(now, out);
        poll_claims();
    }
}

void CheckoutHost::on_join(core::Outbox& out, core::PlayerId id) const
{
    for (const auto& [station, basket] : m_sent)
    {
        out.to_player(id, basket);
    }
}

// Who each register is serving next. Polled, so customers already at the counter when the session
// starts or a player joins are covered too.
void CheckoutHost::poll_registers(double now, core::Outbox& out)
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
            continue; // already sent, or a client just served it and it hasn't left the counter yet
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
        out.broadcast(std::move(basket));
    }
}

// Pay and finish the customer the way the register or the pump would have.
void CheckoutHost::on_result(core::PlayerId from, const core::CheckoutResultMsg& result)
{
    if (!m_running)
    {
        return;
    }
    if (!m_claims.may_finish(from, result.customer))
    {
        log_warn(k_system, std::format("player {} finished customer {}, but player {} is serving it; ignored", from,
                                       result.customer, m_claims.find(result.customer)->player));
        return;
    }
    UObject* pawn = m_customers->host_customer(result.customer);
    UObject* station = m_entities->actor(result.station);
    UObject* task = task_at(result.customer, result.station);
    const bool fuel = task && class_name(task) == k_fuel_task_name;
    if (!task)
    {
        log_warn(k_system, std::format("player {} finished customer {}, but it is no longer at station {}; ignored",
                                       from, result.customer, result.station));
        return;
    }
    // Paying twice is worse than a lost result. A client's puppet as the assistant is fine.
    if (const Assistant by = assistant_of(task); by == Assistant::LocalPlayer || by == Assistant::Employee)
    {
        log_warn(k_system, std::format("player {} finished customer {}, but {} is serving it; ignored", from,
                                       result.customer, serving_text(by)));
        return;
    }
    // A result can arrive before its own Serve claim, so with no claim the assistant must be nobody or the
    // sender's puppet.
    if (!m_claims.find(result.customer) && assistant_of(task) == Assistant::Other &&
        field_object(task, STR("Assistant")) != m_puppets->character(from))
    {
        log_warn(k_system, std::format("player {} finished customer {}, but another player is serving it; ignored",
                                       from, result.customer));
        return;
    }
    m_claims.forget(result.customer);
    m_claim_logged.erase(result.customer);
    const float money = fuel ? fuel_pay(from, result, station) : result.money;
    // Task Result adds its stats to the host player's StatKeeper; they belong to the player who served.
    StatCreditScope credit(from);
    FunctionCall finished(pawn, STR("OnFinishedTask"));
    const bool paid =
        finished.set<UObject*>("FinishedTaskClass", task->GetClassPrivate()) &&
        finished.set<std::uint8_t>("RenownReason", fuel ? k_fuel_customer_served : k_shop_customer_served) &&
        finished.set<std::uint8_t>("TaskResult", result.result) && finished.set<float>("TotalMoney", money) &&
        finished.invoke();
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
    log_info(k_system,
             std::format("player {} {} customer {}: {}, {:.2f}{}", from, fuel ? "fuelled" : "served", result.customer,
                         result_text(result.result), money, paid && done ? "" : " (could not finish it on the host)"));
}

// The client's pump ran the game's own payout with the shared price. That formula is native and untraced,
// so the host only caps it at what the fuel could be worth here and logs both for comparison.
float CheckoutHost::fuel_pay(core::PlayerId from, const core::CheckoutResultMsg& result, UObject* pump)
{
    const float price =
        fuel_sell_price(m_singletons.find(L"TrafficManagerSubsystem", m_now), k_fuel_type.get(pump).value_or(0));
    if (price <= 0.f)
    {
        return result.money;
    }
    const float limit = core::fuel_pay_limit(result.spent_fuel, price);
    log_info(k_system, std::format("player {}'s fill: {:.2f} L at {:.2f} here is {:.2f}; the client's game pays {:.2f}",
                                   from, result.spent_fuel, price, result.spent_fuel * price, result.money));
    if (result.money <= limit)
    {
        return result.money;
    }
    log_warn(k_system, std::format("player {}'s fill paid {:.2f}, more than {:.2f} L can be worth; paying {:.2f}", from,
                                   result.money, result.spent_fuel, limit));
    return limit;
}

// The customer's register or pump task at that station, or null if it is doing something else.
UObject* CheckoutHost::task_at(core::NetId customer, core::NetId station) const
{
    UObject* pawn = m_customers->host_customer(customer);
    UObject* target = m_entities->actor(station);
    UObject* task = k_current_task.object(pawn);
    const std::string name = task ? class_name(task) : "";
    if (!target || (name != k_cash_task_name && name != k_fuel_task_name) || k_target_actor.object(pawn) != target)
    {
        return nullptr;
    }
    return task;
}

core::ActionReply CheckoutHost::on_serve(core::PlayerId from, core::NetId customer, std::span<const std::uint8_t> args)
{
    const auto serve = core::decode_serve(args);
    if (!serve)
    {
        return {core::ActionStatus::BadArgs, {}, std::nullopt};
    }
    if (!m_running)
    {
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    if (!serve->serving)
    {
        release(from, customer, "the checkout stopped");
        return {};
    }
    return claim(from, customer, serve->station);
}

core::ActionReply CheckoutHost::claim(core::PlayerId from, core::NetId customer, core::NetId station)
{
    UObject* task = task_at(customer, station);
    UObject* puppet = m_puppets->character(from);
    const Assistant by = assistant_of(task);
    std::string why;
    if (!task)
    {
        why = "it is no longer at that station";
    }
    else if (by == Assistant::LocalPlayer || by == Assistant::Employee)
    {
        why = std::string(serving_text(by)) + " is serving it";
    }
    else if (!puppet)
    {
        why = "the player's character isn't spawned here yet";
    }
    else if (!m_claims.claim(from, customer, station))
    {
        why = std::format("player {} is serving it", m_claims.find(customer)->player);
    }
    if (!why.empty())
    {
        log_warn(k_system, std::format("player {} started serving customer {}, but {}; it isn't marked as served here",
                                       from, customer, why));
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    const bool set = set_assistant(task, puppet) && field_object(task, STR("Assistant")) == puppet;
    log_info(k_system, std::format("player {} is serving customer {} at station {}; {}", from, customer, station,
                                   set ? "marked as served here" : "could not mark it as served here"));
    return {};
}

void CheckoutHost::release(core::PlayerId player, core::NetId customer, std::string_view why)
{
    const core::ServeClaims::Claim* c = m_claims.find(customer);
    if (!c || c->player != player)
    {
        return;
    }
    UObject* task = task_at(customer, c->station);
    m_claims.release(player, customer);
    m_claim_logged.erase(customer);
    // Only take off what this player put there; the puppet may already be gone when the player left.
    UObject* puppet = m_puppets->character(player);
    UObject* assistant = task ? field_object(task, STR("Assistant")) : nullptr;
    const bool theirs = assistant && (assistant == puppet || (!puppet && assistant_of(task) == Assistant::Other));
    if (theirs)
    {
        set_assistant(task, nullptr);
    }
    log_info(k_system, std::format("player {} stopped serving customer {} ({}){}", player, customer, why,
                                   theirs ? "; it waits to be served again" : ""));
}

void CheckoutHost::on_player_left(core::PlayerId id)
{
    const auto claims = m_claims.all();
    for (const auto& [customer, c] : claims)
    {
        if (c.player == id)
        {
            release(id, customer, "the player left");
        }
    }
}

void CheckoutHost::poll_claims()
{
    const auto claims = m_claims.all();
    for (const auto& [customer, c] : claims)
    {
        UObject* task = task_at(customer, c.station);
        if (!task)
        {
            m_claims.forget(customer);
            m_claim_logged.erase(customer);
            log_info(k_system, std::format("customer {} left station {} while player {} was serving it", customer,
                                           c.station, c.player));
            continue;
        }
        UObject* puppet = m_puppets->character(c.player);
        if (!puppet || field_object(task, STR("Assistant")) == puppet)
        {
            continue;
        }
        const Assistant by = assistant_of(task);
        if (by == Assistant::None)
        {
            set_assistant(task, puppet);
        }
        if (m_claim_logged.insert(customer).second)
        {
            log_info(k_system,
                     std::format("customer {} lost player {} as its assistant here; {}", customer, c.player,
                                 by == Assistant::None ? "set again" : std::string(serving_text(by)) + " took it"));
        }
    }
}

void CheckoutHost::dump_state(std::vector<std::string>& out, double now) const
{
    for (const auto& [station, basket] : m_sent)
    {
        out.push_back(std::format("checkout: register {} sent customer {} with {}", station, basket.customer,
                                  describe(basket.items)));
    }
    for (const auto& [customer, since] : m_waiting_since)
    {
        out.push_back(std::format("checkout: customer {} next in line for {:.1f} s", customer, now - since));
    }
    for (const auto& [customer, claim] : m_claims.all())
    {
        out.push_back(std::format("checkout: player {} is serving customer {} at station {}", claim.player, customer,
                                  claim.station));
    }
    out.push_back(std::format("checkout: served by clients [{}]", core::id_list(m_served)));
}

} // namespace gsscoop::game
