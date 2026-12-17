#include "LoanShare.h"

#include "core/protocol/LoanMessages.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/events/GameEvents.h"
#include "game/Notices.h"
#include "game/PlayerActions.h"
#include "game/players/LocalPlayer.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "loan";
const Prop<UObject*> k_loan_widget{L"LoanWidget"}; // Event_LoanPrologueEnd_C
constexpr const char* k_pay_path = "/Game/NewUI/PC/PcInnerTabs/Services/PC_Bank_WBP.PC_Bank_WBP_C:OnPayLoan_Event";
// The event's GSSGameState.OnGameTimeUpdated handler: counts a minute down and finishes the event when
// the time is up or the credits are paid.
constexpr const char* k_minute_path =
    "/Game/Blueprints/Events/Events/Event_LoanPrologueEnd.Event_LoanPrologueEnd_C:CustomEvent";
// Pays GetCredits() + 5000 into the wallet and zeroes the credits.
constexpr const char* k_q32_finish_path =
    "/Game/Quests/MainQuestLine/Quest_32_PhoneCall3/"
    "MainGame_Q_32_O_01_PhoneCall3.MainGame_Q_32_O_01_PhoneCall3_C:FinishObjective";
// The loan biker's whole graph, latent parts included: it pays the debt from the wallet with PayLoan.
constexpr const char* k_biker_path =
    "/Game/Blueprints/Events/EventsDisplay/DE_LoanBiker.DE_LoanBiker_C:ExecuteUbergraph_DE_LoanBiker";
// What starts or changes a loan; RequestLoan adds its credits without calling the AddCredits UFunction.
constexpr const char* k_credit_paths[] = {"/Script/GSS2.GSSPlayerState:AddCredits",
                                          "/Script/GSS2.PC_BankTab:RequestLoan"};
constexpr const char* k_event_path = "/Game/Blueprints/Events/Events/Event_LoanPrologueEnd.Event_LoanPrologueEnd_C";
constexpr const wchar_t* k_event_class = STR("Event_LoanPrologueEnd_C");
constexpr const wchar_t* k_bank_class = STR("PC_Bank_WBP_C");
// EEconomyDetailedYieldType::LOAN, EMoneyType::Normal (GSS2_enums.hpp)
constexpr std::uint8_t k_yield_loan = 15;
constexpr std::uint8_t k_money_normal = 0;

std::optional<float> read_credits(UObject* state)
{
    FunctionCall call(state, STR("GetCredits"));
    if (!call.valid() || !call.invoke())
    {
        return std::nullopt;
    }
    return call.get<float>("ReturnValue");
}

bool add_credits(UObject* state, float delta)
{
    FunctionCall call(state, STR("AddCredits"));
    return call.set<float>("Credits", delta) && call.invoke();
}

std::optional<float> pay_loan(UObject* state, float amount)
{
    FunctionCall call(state, STR("PayLoan"));
    if (!call.set<float>("HowMuchDoYouWantToPay", amount) || !call.invoke())
    {
        return std::nullopt;
    }
    return call.get<float>("HowMuchYouPaid");
}

// Counted as a loan payment in the PC's economy charts, as the game's own payment would be.
bool take_loan_money(UObject* state, float amount)
{
    FunctionCall call(state, STR("SubtractMoney"));
    return call.set<std::uint8_t>("DetailedYieldType", k_yield_loan) && call.set<float>("Quantity", 1.f) &&
           call.set<float>("money", amount) && call.set<bool>("bTrackEconomy", true) &&
           call.set<std::uint8_t>("MoneyType", k_money_normal) && call.invoke();
}

// The PC's bank tab draws its buttons from the credits only when it opens or pays.
void refresh_bank_tabs()
{
    std::vector<UObject*> tabs;
    find_all_of(k_bank_class, tabs);
    for (UObject* tab : tabs)
    {
        if (live_instance(tab))
        {
            FunctionCall refresh(tab, STR("Refresh"));
            refresh.invoke();
        }
    }
}

} // namespace

void LoanShare::install(HookRegistry& hooks)
{
    hooks.block(k_pay_path, k_system, [this](HookCall& call) { return block_pay(call); });
    hooks.block(k_minute_path, k_system, [this](HookCall&) { return client(); });
    hooks.on(
        k_q32_finish_path, k_system, [this](HookCall&) { guard_money(false, "quest 32"); },
        [this](HookCall&) { guard_money(true, "quest 32"); });
    hooks.on(
        k_biker_path, k_system, [this](HookCall&) { guard_money(false, "the loan biker"); },
        [this](HookCall&) { guard_money(true, "the loan biker"); });
    for (const char* path : k_credit_paths)
    {
        hooks.post(path, k_system, [this](HookCall&) {
            m_poll.reset();
            m_idle.reset();
        });
    }
    m_actions.handle(core::k_action_pay_loan,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_pay(from, args); });
}

void LoanShare::routes(SyncRouter& router)
{
    router.on<core::LoanStateMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::LoanStateMsg& m) { on_state(m, ctx.now); });
}

void LoanShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = true;
    m_now = ctx.now;
}

void LoanShare::stop()
{
    m_running = false;
    m_singletons.clear();
    m_host.reset();
    m_client.reset();
    m_poll.reset();
    m_idle.reset();
    m_requests.clear();
    m_money_before.reset();
    m_applied.reset();
    m_following = false;
}

void LoanShare::tick(SyncContext& ctx)
{
    m_now = ctx.now;
    if (!m_running)
    {
        return;
    }
    send_requests(ctx);
    if (!m_poll.due(ctx.now) || (idle() && !m_idle.due(ctx.now)))
    {
        return;
    }
    if (m_role == core::Role::Client)
    {
        follow_credits();
        follow_timer();
        return;
    }
    const auto state = read_state();
    const bool had_timer = m_host.last() && m_host.last()->timer;
    if (const auto changed = state ? m_host.observe(*state) : std::nullopt)
    {
        ctx.out.broadcast(*changed);
        if (changed->timer != had_timer)
        {
            log_info(k_system, changed->timer ? std::format("the loan timer runs: {} left, credits {:.2f}",
                                                            core::loan_clock_text(changed->left), changed->credits)
                                              : std::format("the loan timer ended, credits {:.2f}", changed->credits));
        }
        trace(core::LogCat::Money, k_system, "sent credits {:.2f}", changed->credits);
    }
}

// Nothing owed and no deadline: the credit hooks say when that changes, and a slower look covers the rest.
bool LoanShare::idle() const
{
    const std::optional<core::LoanStateMsg> state = m_role == core::Role::Host ? m_host.last() : m_client.host();
    return state && !state->timer && std::fabs(state->credits) < core::k_credit_epsilon;
}

void LoanShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (const auto state = m_running ? read_state() : std::nullopt)
    {
        ctx.out.to_player(id, *state);
    }
}

std::string LoanShare::dump() const
{
    const auto& shown = m_role == core::Role::Host ? m_host.last() : m_client.host();
    if (!m_running || !shown)
    {
        return {};
    }
    return std::format("loan: credits {:.2f}, timer {}", shown->credits,
                       shown->timer ? core::loan_clock_text(shown->left) + " left" : std::string("off"));
}

UObject* LoanShare::loan_event()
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

// The timer widget shows the time left and the credits owed, from the event's clock and GetCredits.
void LoanShare::redraw(UObject* event)
{
    UObject* widget = k_loan_widget.get(event).value_or(nullptr);
    const auto left = event_clock(event);
    if (widget && live_instance(widget) && left)
    {
        call_with_clock(widget, STR("UpdateTimeProgress"), "TimeStruct", *left);
    }
}

std::optional<core::LoanStateMsg> LoanShare::read_state()
{
    const auto credits = read_credits(m_wallet.player_state(m_now));
    if (!credits || !std::isfinite(*credits))
    {
        return std::nullopt;
    }
    core::LoanStateMsg state{std::clamp(*credits, -core::k_max_credits, core::k_max_credits), false, {}};
    if (const auto left = event_clock(loan_event()))
    {
        state.timer = true;
        state.left = core::loan_time_left(*left);
    }
    return state;
}

// The host's own PlayerState:PayLoan takes the payment. Whatever it leaves undone of "money out, credits
// in" is done by hand, so the payment lands whatever the native function covers.
core::ActionReply LoanShare::on_pay(core::PlayerId from, std::span<const std::uint8_t> args)
{
    const auto asked = core::decode_loan_amount(args);
    if (!asked)
    {
        return {core::ActionStatus::BadArgs, {}, std::nullopt};
    }
    UObject* state = m_running && m_role == core::Role::Host ? m_wallet.player_state(m_now) : nullptr;
    const auto credits = read_credits(state);
    const auto money = m_wallet.read(m_now);
    const float pay = credits && money ? core::loan_payment(*asked, *credits, *money) : 0.f;
    if (pay <= 0.f)
    {
        log_warn(k_system, std::format("player {} asked to pay {:.2f} of the loan; nothing to pay (credits {:.2f}, "
                                       "money {:.2f})",
                                       from, *asked, credits.value_or(0.f), money.value_or(0.f)));
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    const auto reported = pay_loan(state, pay);
    const auto fix = core::loan_pay_fix(pay, *money, m_wallet.read(m_now).value_or(*money), *credits,
                                        read_credits(state).value_or(*credits));
    if (fix.take_money > 0.f)
    {
        take_loan_money(state, fix.take_money);
    }
    if (fix.add_credits > 0.f)
    {
        add_credits(state, fix.add_credits);
    }
    const float now_credits = read_credits(state).value_or(*credits);
    log_info(k_system, std::format("player {} paid {:.2f} of the loan (PayLoan said {:.2f}; by hand: money {:.2f}, "
                                   "credits {:.2f}); credits {:.2f}",
                                   from, pay, reported.value_or(-1.f), fix.take_money, fix.add_credits, now_credits));
    refresh_bank_tabs();
    m_poll.reset();
    return {core::ActionStatus::Accepted, core::encode_loan_amount(now_credits - *credits), std::nullopt};
}

void LoanShare::on_state(const core::LoanStateMsg& state, double now)
{
    if (!m_running)
    {
        return;
    }
    if (!m_client.host())
    {
        log_info(k_system, std::format("sharing the host's loan: credits {:.2f}, timer {}", state.credits,
                                       state.timer ? core::loan_clock_text(state.left) + " left" : std::string("off")));
    }
    m_client.on_state(state, now);
    m_now = now;
    follow_credits();
    follow_timer();
}

void LoanShare::follow_credits()
{
    UObject* state = m_wallet.player_state(m_now);
    const auto local = read_credits(state);
    const auto fix = local ? m_client.credit_fix(*local) : std::nullopt;
    if (!fix || !add_credits(state, *fix))
    {
        return;
    }
    const float host = m_client.host()->credits;
    if (m_applied && std::fabs(*m_applied - *local) >= core::k_credit_epsilon)
    {
        log_info(k_system,
                 std::format("this game changed the credits to {:.2f}; set back to the host's {:.2f}", *local, host));
    }
    else
    {
        trace(core::LogCat::Money, k_system, "credits {:.2f}, the host's", host);
    }
    m_applied = host;
    refresh_bank_tabs();
    redraw(loan_event());
}

void LoanShare::follow_timer()
{
    UObject* event = loan_event();
    const auto local = event_clock(event);
    const auto& host = m_client.host();
    switch (m_client.timer(local, m_now))
    {
    case core::LoanClient::TimerStep::Follow:
        set_event_clock(event, host->left);
        redraw(event);
        if (!std::exchange(m_following, true))
        {
            log_info(k_system,
                     std::format("following the host's loan timer: {} left", core::loan_clock_text(host->left)));
        }
        break;
    case core::LoanClient::TimerStep::Finish:
        log_info(k_system, "the host's loan timer ended; ending this game's");
        finish_event(event);
        m_following = false;
        break;
    case core::LoanClient::TimerStep::Spawn:
        if (spawn_event(m_classes, find_local_controller(), core::RunningEvent{k_event_path, host->left, {}}))
        {
            log_info(k_system,
                     std::format("started the host's loan timer here: {} left", core::loan_clock_text(host->left)));
        }
        else
        {
            log_warn(k_system, "could not start the host's loan timer here (SpawnEvent failed); trying again");
        }
        break;
    case core::LoanClient::TimerStep::None:
        break;
    }
}

bool LoanShare::block_pay(HookCall& call)
{
    if (!client())
    {
        return false;
    }
    const auto amount = call.get<float>("Value");
    if (!amount || !core::decode_loan_amount(core::encode_loan_amount(*amount)))
    {
        log_warn(k_system,
                 std::format("the bank tab paid an unusable amount ({}); nothing was sent", amount.value_or(0.f)));
        return true;
    }
    m_requests.push_back(*amount);
    log_info(k_system, std::format("asked the host to pay {:.2f} of the loan", *amount));
    return true;
}

// Quest 32's finish pays the loan refund into the wallet, and the loan biker takes the debt out of it. The
// host's own copies change the shared wallet, so a client's change would be counted twice through the
// wallet sync: it is undone here before the wallet sync can see it.
void LoanShare::guard_money(bool after, const char* what)
{
    if (!client())
    {
        return;
    }
    if (!after)
    {
        m_money_before = m_wallet.read(m_now);
        return;
    }
    const auto before = std::exchange(m_money_before, std::nullopt);
    const auto now = m_wallet.read(m_now);
    if (!before || !now || std::fabs(*now - *before) < core::k_credit_epsilon)
    {
        return;
    }
    m_wallet.add(*before - *now, m_now);
    log_info(k_system, std::format("{} changed the wallet by {:+.2f} here; undone, the host's copy changes the shared "
                                   "wallet",
                                   what, *now - *before));
}

void LoanShare::send_requests(SyncContext& ctx)
{
    for (const float amount : std::exchange(m_requests, {}))
    {
        auto done = [this, amount](const core::ActionOutcome& outcome) {
            if (outcome.status == core::ActionStatus::Accepted)
            {
                const auto paid = core::decode_loan_amount(outcome.data);
                log_info(k_system, std::format("the host took {:.2f} of the loan", paid.value_or(amount)));
                return;
            }
            log_warn(k_system, std::format("the host did not take the loan payment of {:.2f} (status {})", amount,
                                           static_cast<int>(outcome.status)));
            m_notices.add("The host could not take the loan payment.", core::ToastKind::Warning);
        };
        m_actions.request(ctx, core::k_action_pay_loan, core::k_no_entity, core::encode_loan_amount(amount),
                          std::move(done));
    }
}

} // namespace gsscoop::game
