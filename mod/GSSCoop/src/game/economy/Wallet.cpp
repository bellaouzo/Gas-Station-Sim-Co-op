#include "Wallet.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/players/LocalPlayer.h"
#include "StationCounters.h"

#include <cmath>
#include <cstdint>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_search_interval = 2.0;
// EEconomyDetailedYieldType / EEconomyGeneralYieldType::NOT_RELEVANT and EMoneyType::Normal (GSS2_enums.hpp)
constexpr std::uint8_t k_detailed_not_relevant = 35;
constexpr std::uint8_t k_general_not_relevant = 2;
constexpr std::uint8_t k_money_normal = 0;

bool live_state(UObject* obj)
{
    return obj && !obj->IsUnreachable() && !obj->HasAnyInternalFlags(EInternalObjectFlags::PendingKill) &&
           !obj->HasAnyFlags(RF_ClassDefaultObject) && !obj->HasAnyFlags(RF_ArchetypeObject);
}

} // namespace

// The HUD shows the local controller's PlayerState. Other GSSPlayerStates (remote players, one left over
// from the last map) must not be read or written.
UObject* Wallet::player_state(double now)
{
    if (UObject* cached = m_state.Get(); live_state(cached))
    {
        return cached;
    }
    m_state = FWeakObjectPtr();
    if (now < m_next_search)
    {
        return nullptr;
    }
    m_next_search = now + k_search_interval;
    UObject* pc = find_local_controller();
    auto** state = pc ? pc->GetValuePtrByPropertyNameInChain<UObject*>(STR("PlayerState")) : nullptr;
    if (!state || !live_state(*state))
    {
        return nullptr;
    }
    m_state = FWeakObjectPtr(*state);
    log_info("money", "reading the wallet on " + narrow((*state)->GetFullName()));
    return *state;
}

std::optional<float> Wallet::read(double now)
{
    FunctionCall call(player_state(now), STR("GetMoney"));
    if (!call.valid() || !call.invoke())
    {
        return std::nullopt;
    }
    const auto money = call.get<float>("ReturnValue");
    if (!money && !std::exchange(m_read_warned, true))
    {
        log_error("money", "GSSPlayerState:GetMoney has no float ReturnValue; money sharing is off");
    }
    return money;
}

bool Wallet::add(float delta, double now)
{
    const bool earn = delta > 0.f;
    FunctionCall call(player_state(now), earn ? STR("AddMoney") : STR("SubtractMoney"));
    const bool ok = call.valid() && call.set<std::uint8_t>("DetailedYieldType", k_detailed_not_relevant) &&
                    call.set<float>("Quantity", 1.f) && call.set<float>("money", std::fabs(delta)) &&
                    call.set<bool>("bTrackEconomy", false) && call.set<std::uint8_t>("MoneyType", k_money_normal) &&
                    (!earn || call.set<std::uint8_t>("ForcedYieldType", k_general_not_relevant));
    if (!ok)
    {
        if (!std::exchange(m_write_warned, true))
        {
            log_error("money", "GSSPlayerState:AddMoney/SubtractMoney parameters don't match; can't apply "
                               "the shared balance");
        }
        return false;
    }
    EconomyTotalsHold hold(m_economy.find(k_economy_class, now));
    return call.invoke();
}

} // namespace gsscoop::game
