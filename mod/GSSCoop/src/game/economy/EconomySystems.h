#pragma once
// The money, loans, stats and clock systems, as one member of SyncSystems. Made in this order.
#include "BankLoanShare.h"
#include "ChartShare.h"
#include "ClockShare.h"
#include "game/Notices.h"
#include "game/PlayerActions.h"
#include "LoanBikerShare.h"
#include "LoanShare.h"
#include "MoneyShare.h"
#include "StatsShare.h"

namespace gsscoop::game
{

struct EconomySystems
{
    EconomySystems(PlayerActions& actions, Notices& notices) : loan{actions, notices}, bank_loan{actions, notices} {}

    MoneyShare money;
    LoanShare loan;
    BankLoanShare bank_loan;
    LoanBikerShare loan_biker;
    StatsShare stats;
    ChartShare charts;
    ClockShare clock;
};

} // namespace gsscoop::game
