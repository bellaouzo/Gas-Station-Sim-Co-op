#include "Wallet.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"

#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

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

} // namespace

UObject* Wallet::player_state(double now)
{
    if (UObject* cached = m_state.Get(); cached && !cached->IsUnreachable())
    {
        return cached;
    }
    if (now < m_next_search)
    {
        return nullptr;
    }
    m_next_search = now + k_search_interval;
    std::vector<UObject*> found;
    UObjectGlobals::FindAllOf(STR("GSSPlayerState"), found);
    for (UObject* obj : found)
    {
        if (obj && !obj->IsUnreachable() && !obj->HasAnyFlags(RF_ClassDefaultObject) &&
            !obj->HasAnyFlags(RF_ArchetypeObject))
        {
            m_state = FWeakObjectPtr(obj);
            return obj;
        }
    }
    return nullptr;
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
    return call.invoke();
}

} // namespace gsscoop::game
