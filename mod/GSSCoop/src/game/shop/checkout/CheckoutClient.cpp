#include "CheckoutClient.h"

#include "BeltClear.h"
#include "CashRegister.h"
#include "CheckoutLayout.h"
#include "core/DumpText.h"
#include "game/customers/CustomerShare.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "StationUse.h"

#include <format>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;
using namespace cash;

constexpr const char* k_register_click = "/Game/Blueprints/Buildings/CashShop_BP.CashShop_BP_C:SimpleInteraction";
// The register's "can the player use me" check asks this about the player and the customer in line.
// It refuses a replica (no AI controller), which shows "You can't use it right now".
constexpr const char* k_can_interact = "/Game/Blueprints/Buildings/CashShop_BP.CashShop_BP_C:CanBeInteractable";
constexpr const char* k_allow_customer = "/Script/GSS2.GSSFunctionLibrary:HasAllowPlayerAndCustomer";
// The register task's start. The register's 8 s queue reset reruns it for every queued customer, and on a
// replica it adds the basket to the register's product counter again each time.
constexpr const char* k_task_start = "/Game/Blueprints/AI/Humans/Task/GoToCash.GoToCash_C:StartTask";
// The register task's reactions (thanks or anger). A replica gets the host customer's reaction instead.
constexpr const char* k_task_reactions[] = {"/Game/Blueprints/AI/Humans/Task/GoToCash.GoToCash_C:OnTaskSuccess",
                                            "/Game/Blueprints/AI/Humans/Task/GoToCash.GoToCash_C:OnTaskFailure"};

} // namespace

void CheckoutClient::install(HookRegistry& hooks)
{
    hooks.pre(k_register_click, k_system, [this](HookCall& call) { log_register(call.self(), "clicked"); });
    hooks.pre(k_can_interact, k_system, [this](HookCall& call) {
        m_allowing = staged_at(call.self());
        m_allow_register = call.self();
    });
    hooks.post(k_can_interact, k_system, [this](HookCall&) {
        m_allowing = core::k_no_entity;
        m_allow_register = nullptr;
    });
    hooks.post(k_allow_customer, k_system, [this](HookCall& call) {
        // The car lift asks the same question; only the register whose own check is running gets the answer.
        if (m_allowing != core::k_no_entity && m_allow_register && call.caller_self() == m_allow_register &&
            call.set_return(true) && m_allow_logged.insert(m_allowing).second)
        {
            log_info(k_system, std::format("the register may serve host customer {}", m_allowing));
        }
    });
    hooks.block(k_task_start, k_system, [this](HookCall& call) { return on_task_start(call); });
    for (const char* path : k_task_reactions)
    {
        hooks.block(path, k_system, [this](HookCall& call) { return is_replica_task(call); });
    }
}

void CheckoutClient::start(EntityRegistry& entities, CustomerShare& customers, const ItemShare& items)
{
    stop();
    m_entities = &entities;
    m_customers = &customers;
    m_items = &items;
    m_running = true;
}

void CheckoutClient::stop()
{
    for (auto& [station, s] : m_staged)
    {
        s.unstage();
    }
    detach();
}

void CheckoutClient::detach()
{
    m_staged.clear();
    m_pending.clear();
    m_outgoing.clear();
    m_reported.clear();
    m_serve.clear();
    m_allow_logged.clear();
    m_allowing = core::k_no_entity;
    m_allow_register = nullptr;
    m_registers_reset = false;
    m_running = false;
}

void CheckoutClient::tick(double now, core::Outbox& out)
{
    if (!m_running)
    {
        return;
    }
    if (!m_registers_reset && m_customers->showing_replicas())
    {
        reset_registers();
    }
    for (const auto& msg : m_outgoing.take())
    {
        out.to_host(msg);
    }
    settle_queues();
    const bool watch = !m_watch.waiting(now);
    for (auto& [station, s] : m_staged)
    {
        if (!s.queued() && !s.failed())
        {
            if (s.stage())
            {
                m_reported.erase(s.basket().customer);
                log_register(s.station(), "staged");
            }
            continue;
        }
        if (s.queued() && !m_reported.contains(s.basket().customer)) // once paid it must not be served again
        {
            s.keep_at_head();
        }
        if (s.queued() && watch)
        {
            s.check_belt();
            s.watch();
        }
    }
    if (watch)
    {
        m_watch.wait(now);
    }
    track_serving();
}

// The host marks its customer as served while the checkout here runs, so its own register and
// employees leave it alone. A checkout that paid needs no stop: the host finishes the customer.
void CheckoutClient::track_serving()
{
    std::map<core::NetId, core::NetId> serving;
    for (const auto& [station, s] : m_staged)
    {
        if (s.queued() && minigame_active(s.station()))
        {
            serving[s.basket().customer] = station;
        }
    }
    m_serve.update(serving, m_reported);
}

// Leaving the queue mid-checkout makes every scan fail, so a replica that should go, or a register
// with a new host customer, waits until the checkout ends.
void CheckoutClient::settle_queues()
{
    for (auto it = m_staged.begin(); it != m_staged.end();)
    {
        if (it->second.leaving() && !minigame_active(it->second.station()))
        {
            it->second.unstage();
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
}

// Its own customers were removed when it joined, but its registers may still think one waits, and
// products left on a belt stop every checkout there.
void CheckoutClient::reset_registers()
{
    const auto found = registers(*m_entities);
    if (found.empty())
    {
        return; // not matched to the host's entities yet
    }
    for (const auto& [station, obj] : found)
    {
        FunctionCall(obj, STR("ResetQueue")).invoke();
        set_waiting(obj, false);
        clear_basket(obj); // the removed customer's products are still listed
        const std::int32_t left = clear_leftovers(obj);
        const SpawnPointReport points = clear_spawn_points(obj, *m_items);
        if (left > 0 || points.removed > 0)
        {
            log_info(k_system, std::format("cleared the belt of register {}: {} product(s) from an earlier checkout, "
                                           "{} loose product(s) at the spawn points; found there: {}",
                                           narrow(obj->GetName()), left, points.removed, points.found));
        }
        else if (log_on(core::LogCat::Checkout))
        {
            log_verbose(k_system,
                        std::format("belt spawn points of register {}: {}", narrow(obj->GetName()), points.found));
        }
    }
    m_registers_reset = true;
    log_info(k_system, std::format("cleared {} register queue(s) left by this game's own customers", found.size()));
}

core::NetId CheckoutClient::staged_at(UObject* station) const
{
    if (!m_running || !station)
    {
        return core::k_no_entity;
    }
    for (const auto& [id, s] : m_staged)
    {
        // Starting a checkout on an empty basket crashed the game once, so never allow that.
        if (s.queued() && s.station() == station && array_size(station, k_products_to_scan) > 0)
        {
            // A host worker is serving it: the game's own "can't use it right now" stands, as on the host.
            const auto* task = m_customers ? m_customers->tasks().find(s.basket().customer) : nullptr;
            if (task && task->assistant == core::k_worker_assistant)
            {
                return core::k_no_entity;
            }
            return s.basket().customer;
        }
    }
    return core::k_no_entity;
}

void CheckoutClient::on_basket(const core::CheckoutBasketMsg& basket)
{
    if (!m_running || !m_customers->showing_replicas())
    {
        return;
    }
    auto it = m_staged.find(basket.station);
    if (it != m_staged.end())
    {
        if (it->second.basket().customer == basket.customer)
        {
            return;
        }
        if (minigame_active(it->second.station()))
        {
            m_pending[basket.station] = basket; // after this checkout
            return;
        }
        it->second.unstage();
        m_staged.erase(it);
    }
    m_staged.emplace(basket.station, StagedCustomer(basket, *m_entities, *m_customers, *m_items, m_classes));
}

void CheckoutClient::on_task(const core::CustomerTaskMsg& task)
{
    for (auto it = m_staged.begin(); it != m_staged.end();)
    {
        const bool still_paying = task.task == k_cash_task_name && task.target == it->first;
        if (it->second.basket().customer == task.id && !still_paying)
        {
            if (it->second.queued() && minigame_active(it->second.station()))
            {
                it->second.leave(); // tick() unstages it once the checkout ends
                ++it;
                continue;
            }
            it->second.unstage();
            it = m_staged.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

// The replica is destroyed next, so a checkout in progress on it has to end first.
void CheckoutClient::on_customer_gone(core::NetId id)
{
    for (auto it = m_staged.begin(); it != m_staged.end();)
    {
        if (it->second.basket().customer == id)
        {
            end_checkout(it->second);
            it->second.unstage();
            it = m_staged.erase(it);
        }
        else
        {
            ++it;
        }
    }
    std::erase_if(m_pending, [id](const auto& entry) { return entry.second.customer == id; });
    m_reported.erase(id);
}

void CheckoutClient::end_checkout(const StagedCustomer& s)
{
    UObject* station = s.station();
    if (!s.queued() || !minigame_active(station))
    {
        return;
    }
    if (cancel_checkout(station))
    {
        log_info(k_system,
                 std::format("host customer {} left during the checkout here; cancelled it", s.basket().customer));
    }
    else
    {
        log_warn(k_system, std::format("host customer {} left during the checkout here, and the checkout could "
                                       "not be cancelled",
                                       s.basket().customer));
    }
}

bool CheckoutClient::is_replica_task(HookCall& call) const
{
    return m_running && m_customers->replica_id(k_task_customer.object(call.self())) != core::k_no_entity;
}

bool CheckoutClient::on_task_start(HookCall& call)
{
    if (!is_replica_task(call))
    {
        return false;
    }
    UObject* replica = k_task_customer.object(call.self());
    const core::NetId id = m_customers->replica_id(replica);
    for (auto& [station, s] : m_staged)
    {
        if (s.basket().customer == id && !m_reported.contains(id) && k_current_task.object(replica) == call.self())
        {
            s.restore_head(replica);
        }
    }
    return true;
}

// A replica must never pay locally. If it was checked out here, the host settles it instead.
bool CheckoutClient::on_task_result(HookCall& call)
{
    if (!m_running)
    {
        return false;
    }
    const core::NetId id = m_customers->replica_id(call.self());
    if (id == core::k_no_entity)
    {
        return false; // the client's own customer
    }
    if (ending_use())
    {
        return true; // ended by the mod; the host or the station's winner settles the customer
    }
    for (const auto& [station, s] : m_staged)
    {
        if (s.basket().customer == id && m_reported.insert(id).second)
        {
            core::CheckoutResultMsg msg{station, id, call.get<std::uint8_t>("TaskResult").value_or(k_task_ignore),
                                        call.get<float>("money").value_or(0.f)};
            if (msg.money < 0.f || msg.money > core::k_max_checkout_money)
            {
                msg.money = 0.f;
            }
            log_info(k_system, std::format("checked out host customer {}: {}, {:.2f}; the host pays", id,
                                           result_text(msg.result), msg.money));
            if (UObject* obj = s.station(); obj && log_on(core::LogCat::Checkout))
            {
                log_verbose(k_system, "register at the end: " + register_state(obj, call.self()));
            }
            m_outgoing.push(msg);
        }
    }
    return true;
}

void CheckoutClient::dump_state(std::vector<std::string>& out) const
{
    for (const auto& [station, s] : m_staged)
    {
        out.push_back(std::format("checkout: host customer {} staged at register {}, {}{}{}; basket {}",
                                  s.basket().customer, station, s.queued() ? "queued" : "not queued yet",
                                  s.failed() ? ", failed" : "", s.leaving() ? ", leaving" : "",
                                  describe(s.basket().items)));
    }
    for (const auto& [station, basket] : m_pending)
    {
        out.push_back(
            std::format("checkout: next basket at register {} waits for host customer {}", station, basket.customer));
    }
    out.push_back(
        std::format("checkout: {} staged, results sent for [{}]", m_staged.size(), core::id_list(m_reported)));
}

// What the register thinks of its queue, to see why a checkout does or doesn't start.
void CheckoutClient::log_register(UObject* station, const char* when)
{
    if (!m_running || !station || !log_on(core::LogCat::Checkout))
    {
        return;
    }
    UObject* current = current_user(station);
    FunctionCall people(station, STR("GetNumPeopleInQueue"));
    const auto count = people.invoke() ? people.get<std::int32_t>("ReturnValue").value_or(-1) : -1;
    const bool waiting = k_customer_waiting.get(station).value_or(false);
    const core::NetId id = m_customers->replica_id(current);
    log_verbose(k_system,
                std::format("register {} {}: current user {} (host customer {}), {} in queue, waiting {}, "
                            "{} host customer(s) placed at registers here; {}",
                            narrow(station->GetName()), when, current ? narrow(current->GetName()) : "none", id, count,
                            waiting ? "yes" : "no", m_staged.size(), register_state(station, current)));
}

} // namespace gsscoop::game
