#pragma once
// The game's own calls LoanShare makes on a GSSPlayerState for the loan's credits, and the bank tab's
// redraw. Game thread only.
#include <optional>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game::loan
{

std::optional<float> read_credits(RC::Unreal::UObject* state);
bool add_credits(RC::Unreal::UObject* state, float delta);
// PlayerState:PayLoan; what it says was paid.
std::optional<float> pay_loan(RC::Unreal::UObject* state, float amount);
// Counted as a loan payment in the PC's economy charts, as the game's own payment would be.
bool take_loan_money(RC::Unreal::UObject* state, float amount);
// The PC's bank tab draws its buttons from the credits only when it opens or pays.
void refresh_bank_tabs();

} // namespace gsscoop::game::loan
