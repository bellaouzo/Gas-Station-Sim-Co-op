#include "TutorialObjectives.h"

#include "game/engine/ActorRead.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/maintenance/Graffiti.h"

#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FWeakObjectPtr.hpp>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "quests";

// Q21's StartObjective sprays a DenisDecal_C on every wall tagged DecalEvent. The host's are copied here
// already, so the client's own would be a second set that nobody else sees.
constexpr std::wstring_view k_dennis_objective = L"MainGame_Q_21_O_01_GetRidOfDenis_C";

// Q30 finishes when the loan timer runs out, straight from bytecode, so its finish can't be blocked.
// The host's timer decides it.
constexpr const char* k_loan_runs_out = "/Game/Quests/MainQuestLine/Quest_30_CashRegister/"
                                        "MainGame_Q_30_O_01_CashRegister.MainGame_Q_30_O_01_CashRegister_C:"
                                        "OnLoanEventTimeRunsOut";

bool called_by(UFunction* caller, std::wstring_view class_name)
{
    UObject* owner = caller ? caller->GetOuterPrivate() : nullptr;
    return owner && owner->GetName() == class_name;
}

} // namespace

void TutorialObjectives::install(HookRegistry& hooks, ClientFn client)
{
    m_client = std::move(client);
    hooks.post("/Script/Engine.GameplayStatics:FinishSpawningActor", k_system, [this](HookCall& call) {
        if (m_client() && called_by(call.caller(), k_dennis_objective))
        {
            on_spawned(call.result<UObject*>().value_or(nullptr));
        }
    });
    hooks.block(k_loan_runs_out, k_system, [this](HookCall&) { return m_client(); });
}

void TutorialObjectives::on_spawned(UObject* actor)
{
    if (!actor || !is_a(actor, L"DenisDecal_C"))
    {
        return;
    }
    // Gone before the wall lists it, and before the litter share could take it for the host's.
    m_removed.push_back(actor);
    FWeakObjectPtr weak(actor);
    destroy_actor(weak);
}

void TutorialObjectives::tick()
{
    if (m_removed.empty())
    {
        return;
    }
    const int taken = remove_from_walls(m_removed);
    log_info(k_system, std::format("removed this game's own {} Dennis graffiti ({} wall entries); the host's are "
                                   "copied here",
                                   m_removed.size(), taken));
    m_removed.clear();
}

} // namespace gsscoop::game
