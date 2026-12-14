#include "BankLoanShare.h"

#include "core/protocol/EventMessages.h"
#include "core/sync/LoanSync.h"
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
constexpr const char* k_bank_path = "/Game/NewUI/PC/PcInnerTabs/Services/PC_Bank_WBP.PC_Bank_WBP_C";
// The bank tab's EventClass: a bank loan runs the same deadline event as the prologue loan.
constexpr const wchar_t* k_event_class = STR("Event_LoanPrologueEnd_C");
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

constexpr std::initializer_list<EntryField> k_loan_fields{{L"LoanAmount", 0x0, 4},
                                                          {L"PayOffAmount", 0x4, 4},
                                                          {L"TimeToPayBack", 0x8, 0x10},
                                                          {L"VolcanoAngerIncrease", 0x18, 4}};
// UPC_BankTab
const Prop<RawLoan> k_selected{L"SelectedLoan", k_loan_fields};
const Prop<UObject*> k_loans_asset{L"Loans"};
const Prop<UObject*> k_debt_text{L"DebtAmmount"};
// ULoansDataAsset
const ArrayLayout k_loans{L"Loans", sizeof(RawLoan), k_loan_fields};
const LayoutTable k_layout{"bank loans",
                           {{L"/Script/GSS2.PC_BankTab", {&k_selected, &k_loans_asset, &k_debt_text}},
                            {L"/Script/GSS2.LoansDataAsset", {&k_loans}}}};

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
    return k_selected.ptr(tab);
}

// Loans_DA, the list the bank tab shows
std::vector<RawLoan> loan_list(UObject* tab)
{
    const RawArray* arr = k_loans.array(k_loans_asset.get(tab).value_or(nullptr));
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
    if (!selected || !k_debt_text.get(tab).value_or(nullptr))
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

} // namespace

void BankLoanShare::install(HookRegistry& hooks)
{
    hooks.block(k_request_path, k_system, [this](HookCall& call) { return block_request(call); });
    m_actions.handle(core::k_action_take_loan,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_take(from, args); });
}

void BankLoanShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_running = check_layout(k_system, k_layout);
    m_now = ctx.now;
}

void BankLoanShare::stop()
{
    SyncSystem::stop();
    m_singletons.clear();
    m_requests.clear();
}

void BankLoanShare::tick(SyncContext& ctx)
{
    m_now = ctx.now;
    if (m_running)
    {
        send_requests(ctx);
    }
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
    return {core::ActionStatus::Accepted, core::encode_loan_amount(got >= core::k_credit_epsilon ? got : loan.amount),
            std::nullopt};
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
