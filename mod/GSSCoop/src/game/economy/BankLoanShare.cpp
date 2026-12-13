#include "BankLoanShare.h"

#include "core/protocol/EventMessages.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/RawTypes.h"
#include "game/events/GameEvents.h"
#include "game/Notices.h"
#include "game/PlayerActions.h"
#include "game/players/LocalPlayer.h"

#include <cmath>
#include <format>
#include <limits>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "loan";
// Pay_Off_Request_Loan_WBP's OnLoanRequested, which calls PC_BankTab:RequestLoan with an empty string:
// the loan is the tab's SelectedLoan, set by PickLoan when a loan button is pressed.
constexpr const char* k_request_path = "/Game/NewUI/PC/PcInnerTabs/Services/PC_Bank_WBP.PC_Bank_WBP_C:CustomEvent_0";
// The event's GSSGameState.OnGameTimeUpdated handler: counts a minute down, sends the loan biker when the
// time is up and finishes the event then or once the credits are paid.
constexpr const char* k_minute_path = "/Game/Blueprints/Events/Events/Event_LoanEnd.Event_LoanEnd_C:CustomEvent_0";
constexpr const char* k_event_path = "/Game/Blueprints/Events/Events/Event_LoanEnd.Event_LoanEnd_C";
constexpr const char* k_bank_path = "/Game/NewUI/PC/PcInnerTabs/Services/PC_Bank_WBP.PC_Bank_WBP_C";
constexpr const wchar_t* k_event_class = STR("Event_LoanEnd_C");
constexpr std::int32_t k_max_loans = 64;

// FLoan in UE 4.27
struct RawLoan
{
    float amount;
    float pay_off;
    std::int32_t minutes;
    std::int32_t hours;
    std::int32_t days;
    float time_of_day;
    std::int32_t anger;
};
static_assert(sizeof(RawLoan) == 0x1C);

std::optional<float> read_credits(UObject* state)
{
    FunctionCall call(state, STR("GetCredits"));
    if (!call.valid() || !call.invoke())
    {
        return std::nullopt;
    }
    return call.get<float>("ReturnValue");
}

RawLoan* selected_loan(UObject* tab)
{
    return tab ? tab->GetValuePtrByPropertyNameInChain<RawLoan>(STR("SelectedLoan")) : nullptr;
}

// Loans_DA, the list the bank tab shows
std::vector<RawLoan> loan_list(UObject* tab)
{
    auto** asset = tab ? tab->GetValuePtrByPropertyNameInChain<UObject*>(STR("Loans")) : nullptr;
    const auto* arr = asset && *asset ? (*asset)->GetValuePtrByPropertyNameInChain<RawArray>(STR("Loans")) : nullptr;
    if (!arr || arr->num < 0 || arr->num > k_max_loans || arr->num > arr->max || (arr->num > 0 && !arr->data))
    {
        return {};
    }
    const auto* first = reinterpret_cast<const RawLoan*>(arr->data);
    return {first, first + arr->num};
}

// A bank tab that is never shown, owned by the local controller as the PC's own tabs are. Create runs the
// widget's Initialize, which binds DebtAmmount; Construct only runs once it is on screen.
UObject* make_bank_tab(ReplicaSpawner& classes)
{
    UClass* cls = classes.load_class(k_bank_path);
    UObject* controller = find_local_controller();
    auto* library = find_object_as<UObject>(STR("/Script/UMG.Default__WidgetBlueprintLibrary"));
    FunctionCall create(library, STR("Create"));
    if (!cls || !controller || !create.set<UObject*>("WorldContextObject", controller) ||
        !create.set<UObject*>("WidgetType", cls) || !create.set<UObject*>("OwningPlayer", controller) ||
        !create.invoke())
    {
        return nullptr;
    }
    return create.get<UObject*>("ReturnValue").value_or(nullptr);
}

// RequestLoan takes SelectedLoan and writes the debt into DebtAmmount without checking it is there.
bool request_loan(UObject* tab, const RawLoan& loan)
{
    RawLoan* selected = selected_loan(tab);
    auto** debt = tab->GetValuePtrByPropertyNameInChain<UObject*>(STR("DebtAmmount"));
    if (!selected || !debt || !*debt)
    {
        return false;
    }
    *selected = loan;
    FunctionCall call(tab, STR("RequestLoan"));
    return call.valid() && call.invoke();
}

core::EventClock time_of(const RawLoan& loan)
{
    return {loan.days, loan.hours, loan.minutes, loan.time_of_day};
}

// The widget shows the debt (GetCredits) and the time left, but is only redrawn by the minute tick.
void redraw(UObject* event)
{
    auto** widget = event ? event->GetValuePtrByPropertyNameInChain<UObject*>(STR("NewVar_0")) : nullptr;
    const auto left = event_clock(event);
    if (widget && live_instance(*widget) && left)
    {
        call_with_clock(*widget, STR("UpdateTimeProgress"), "TimeStruct", *left);
    }
}

} // namespace

void BankLoanShare::install(HookRegistry& hooks)
{
    hooks.block(k_request_path, k_system, [this](HookCall& call) { return block_request(call); });
    hooks.block(k_minute_path, k_system, [this](HookCall&) { return client(); });
    m_actions.handle(core::k_action_take_loan,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_take(from, args); });
}

void BankLoanShare::routes(SyncRouter& router)
{
    router.on<core::BankLoanStateMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::BankLoanStateMsg& m) { on_state(m, ctx.now); });
}

void BankLoanShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_now = ctx.now;
}

void BankLoanShare::stop()
{
    SyncSystem::stop();
    m_singletons.clear();
    m_host.reset();
    m_client.reset();
    m_poll.reset();
    m_requests.clear();
    m_drawn_credits.reset();
    m_following = false;
}

void BankLoanShare::tick(SyncContext& ctx)
{
    m_now = ctx.now;
    if (!m_running)
    {
        return;
    }
    send_requests(ctx);
    if (!m_poll.due(ctx.now))
    {
        return;
    }
    if (m_role == core::Role::Client)
    {
        follow();
        return;
    }
    const bool had_timer = m_host.last() && m_host.last()->timer;
    if (const auto changed = m_host.observe(read_state()))
    {
        ctx.out.broadcast(*changed);
        if (changed->timer != had_timer)
        {
            log_info(k_system, changed->timer ? std::format("the bank loan timer runs: {} left",
                                                            core::loan_clock_text(changed->left))
                                              : std::string("the bank loan timer ended"));
        }
    }
}

void BankLoanShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (m_running)
    {
        ctx.out.to_player(id, read_state());
    }
}

std::string BankLoanShare::dump() const
{
    const auto& shown = m_role == core::Role::Host ? m_host.last() : m_client.host();
    if (!m_running || !shown)
    {
        return {};
    }
    return std::format("bank loan: timer {}",
                       shown->timer ? core::loan_clock_text(shown->left) + " left" : std::string("off"));
}

UObject* BankLoanShare::loan_event()
{
    for (UObject* event : active_events(m_singletons.find(STR("GSSGameState"), m_now)))
    {
        if (is_a(event, k_event_class))
        {
            return event;
        }
    }
    return nullptr;
}

core::BankLoanStateMsg BankLoanShare::read_state()
{
    core::BankLoanStateMsg state;
    if (const auto left = event_clock(loan_event()))
    {
        state.timer = true;
        state.left = core::loan_time_left(*left);
    }
    return state;
}

core::ActionReply BankLoanShare::on_take(core::PlayerId from, std::span<const std::uint8_t> args)
{
    const auto asked = core::decode_loan_amount(args);
    if (!asked)
    {
        return {core::ActionStatus::BadArgs, {}, std::nullopt};
    }
    UObject* state = m_running && m_role == core::Role::Host ? m_wallet.player_state(m_now) : nullptr;
    const auto credits = read_credits(state);
    UObject* tab = state ? make_bank_tab(m_classes) : nullptr;
    const std::vector<RawLoan> loans = loan_list(tab);
    std::vector<float> amounts;
    for (const RawLoan& loan : loans)
    {
        amounts.push_back(loan.amount);
    }
    const auto index = core::find_loan(amounts, *asked);
    const auto refusal = core::loan_refusal(credits.value_or(std::numeric_limits<float>::quiet_NaN()),
                                            loan_event() != nullptr, index.has_value());
    if (!tab || refusal != core::LoanRefusal::None)
    {
        log_warn(k_system, std::format("player {} asked for a bank loan of {:.2f}; not taken: {}", from, *asked,
                                       tab ? core::refusal_text(refusal) : "no bank tab could be made"));
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    const RawLoan loan = loans[*index];
    const auto money_before = m_wallet.read(m_now);
    if (!request_loan(tab, loan))
    {
        log_warn(k_system, std::format("player {} asked for a bank loan of {:.2f}; RequestLoan could not run", from,
                                       loan.amount));
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    const float got = m_wallet.read(m_now).value_or(0.f) - money_before.value_or(0.f);
    const float owed = read_credits(state).value_or(*credits);
    const bool timer = loan_event() != nullptr;
    log_info(k_system, std::format("player {} took the bank loan of {:.2f} (pay back {:.2f} in {}): money {:+.2f}, "
                                   "credits {:.2f}, deadline event {}",
                                   from, loan.amount, loan.pay_off, core::loan_clock_text(time_of(loan)), got, owed,
                                   timer ? "running" : "missing"));
    if (got < core::k_credit_epsilon && std::fabs(owed - *credits) < core::k_credit_epsilon)
    {
        log_warn(k_system, "RequestLoan changed neither the money nor the credits");
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    m_poll.reset();
    return {core::ActionStatus::Accepted, core::encode_loan_amount(got >= core::k_credit_epsilon ? got : loan.amount),
            std::nullopt};
}

void BankLoanShare::on_state(const core::BankLoanStateMsg& state, double now)
{
    if (!m_running)
    {
        return;
    }
    if (!m_client.host() || m_client.host()->timer != state.timer)
    {
        log_info(k_system, state.timer ? std::format("the host's bank loan timer runs: {} left",
                                                     core::loan_clock_text(state.left))
                                       : std::string("the host has no bank loan timer"));
    }
    m_client.on_state(state, now);
    m_now = now;
    follow();
}

void BankLoanShare::follow()
{
    UObject* event = loan_event();
    const auto local = event_clock(event);
    switch (m_client.step(local, m_now))
    {
    case core::BankLoanClient::Step::Spawn: {
        const core::EventClock left = m_client.host()->left;
        const bool ok = spawn_event(m_classes, find_local_controller(), core::RunningEvent{k_event_path, left, {}});
        if (ok)
        {
            log_info(k_system,
                     std::format("started the host's bank loan timer here: {} left", core::loan_clock_text(left)));
        }
        else
        {
            log_warn(k_system, "could not start the host's bank loan timer here (SpawnEvent failed)");
        }
        return;
    }
    case core::BankLoanClient::Step::Follow:
        set_event_clock(event, m_client.host()->left);
        redraw(event);
        if (!std::exchange(m_following, true))
        {
            log_info(k_system, std::format("following the host's bank loan timer: {} left",
                                           core::loan_clock_text(m_client.host()->left)));
        }
        break;
    case core::BankLoanClient::Step::Finish:
        log_info(k_system, "the host's bank loan timer ended; ending this game's");
        finish_event(event);
        m_following = false;
        m_drawn_credits.reset();
        return;
    case core::BankLoanClient::Step::None:
        break;
    }
    redraw_on_payment(event);
}

void BankLoanShare::redraw_on_payment(UObject* event)
{
    const auto credits = event ? read_credits(m_wallet.player_state(m_now)) : std::nullopt;
    if (credits && (!m_drawn_credits || std::fabs(*credits - *m_drawn_credits) >= core::k_credit_epsilon))
    {
        redraw(event);
        m_drawn_credits = credits;
    }
}

bool BankLoanShare::block_request(HookCall& call)
{
    if (!client())
    {
        return false;
    }
    const RawLoan* loan = selected_loan(call.self());
    const float amount = loan ? loan->amount : 0.f;
    if (!core::decode_loan_amount(core::encode_loan_amount(amount)))
    {
        log_info(k_system, "the bank tab asked for a loan with none picked; nothing was sent");
        return true;
    }
    m_requests.push_back(amount);
    log_info(k_system, std::format("asked the host for the bank loan of {:.2f}", amount));
    return true;
}

void BankLoanShare::send_requests(SyncContext& ctx)
{
    for (const float amount : std::exchange(m_requests, {}))
    {
        auto done = [this, amount](const core::ActionOutcome& outcome) {
            if (outcome.status == core::ActionStatus::Accepted)
            {
                const auto got = core::decode_loan_amount(outcome.data);
                log_info(k_system,
                         std::format("the host took the bank loan; the wallet got {:.2f}", got.value_or(amount)));
                return;
            }
            log_warn(k_system, std::format("the host did not take the bank loan of {:.2f} (status {})", amount,
                                           static_cast<int>(outcome.status)));
            m_notices.add("The host could not take the loan.", core::ToastKind::Warning);
        };
        m_actions.request(ctx, core::k_action_take_loan, core::k_no_entity, core::encode_loan_amount(amount),
                          std::move(done));
    }
}

} // namespace gsscoop::game
