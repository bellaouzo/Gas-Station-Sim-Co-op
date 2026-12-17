#include "LoanCalls.h"

#include "game/engine/ActorRead.h"
#include "game/engine/CachedObject.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ObjectLookup.h"

#include <cstdint>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsscoop::game::loan
{
namespace
{

using namespace RC::Unreal;

constexpr const wchar_t* k_bank_class = STR("PC_Bank_WBP_C");
// EEconomyDetailedYieldType::LOAN, EMoneyType::Normal (GSS2_enums.hpp)
constexpr std::uint8_t k_yield_loan = 15;
constexpr std::uint8_t k_money_normal = 0;

} // namespace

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

bool take_loan_money(UObject* state, float amount)
{
    FunctionCall call(state, STR("SubtractMoney"));
    return call.set<std::uint8_t>("DetailedYieldType", k_yield_loan) && call.set<float>("Quantity", 1.f) &&
           call.set<float>("money", amount) && call.set<bool>("bTrackEconomy", true) &&
           call.set<std::uint8_t>("MoneyType", k_money_normal) && call.invoke();
}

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

} // namespace gsscoop::game::loan
