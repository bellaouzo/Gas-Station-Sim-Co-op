#include "PuppetLooks.h"

#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"
#include "core/sync/PuppetLooks.h"

#include <Unreal/UObject.hpp>

#include <format>
#include <iterator>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::UObject;

// Older customer models and the bare base bodies first, since the AI manager's lists don't name them,
// then rarely seen customers in case none of those load. Ones the game can spawn are only used when
// nothing else is left; ones that don't load are skipped.
constexpr const char* k_candidates[] = {
    "/Game/Blueprints/AICharacters/Customer_ma_Hoodie01_v01.Customer_ma_Hoodie01_v01_C",
    "/Game/Blueprints/AICharacters/Customer_fe_Tshirt02_v01.Customer_fe_Tshirt02_v01_C",
    "/Game/Blueprints/AICharacters/AIHuman_NBM_Male_BP.AIHuman_NBM_Male_BP_C",
    "/Game/Blueprints/AICharacters/AIHuman_NBM_Female_BP.AIHuman_NBM_Female_BP_C",
    "/Game/Blueprints/AICharacters/Customer_NBM_Ma_13.Customer_NBM_Ma_13_C",
    "/Game/Blueprints/AICharacters/Customer_NBM_FE_10.Customer_NBM_FE_10_C",
    "/Game/Blueprints/AICharacters/Customer_NBM_Ma_17.Customer_NBM_Ma_17_C",
    "/Game/Blueprints/AICharacters/Customer_NBM_FE_20.Customer_NBM_FE_20_C",
    "/Game/Blueprints/AICharacters/Customer_NBM_Ma_18.Customer_NBM_Ma_18_C",
    "/Game/Blueprints/AICharacters/Customer_NBM_FE_40.Customer_NBM_FE_40_C",
    "/Game/Blueprints/AICharacters/Customer_NBM_Ma_27.Customer_NBM_Ma_27_C",
    "/Game/Blueprints/AICharacters/Customer_NBM_FE_50.Customer_NBM_FE_50_C",
    "/Game/Blueprints/AICharacters/Customer_NBM_Ma_37.Customer_NBM_Ma_37_C",
    "/Game/Blueprints/AICharacters/Customer_NBM_Ma_53.Customer_NBM_Ma_53_C",
    "/Game/Blueprints/AICharacters/Customer_NBM_Ma_54.Customer_NBM_Ma_54_C",
};

// Used only if none of the candidates load: the looks players had before, which customers share.
constexpr const char* k_fallback[] = {
    "/Game/Blueprints/AICharacters/Customer_NBM_Ma_30.Customer_NBM_Ma_30_C",
    "/Game/Blueprints/AICharacters/Customer_NBM_FE_12.Customer_NBM_FE_12_C",
};

// UAIManager's character lists (TArray<TSoftClassPtr<AAICharacterBase>>).
constexpr const wchar_t* k_npc_lists[] = {
    L"NormalCharactersToSpawn",     L"DeliveryCharactersToSpawn",     L"PartyCharactersToSpawn",
    L"EmployeeCharactersToSpawn",   L"PoliceCharactersToSpawn",       L"PartySpotCharactersToSpawn",
    L"NBM_NormalCharactersToSpawn", L"NBM_DeliveryCharactersToSpawn", L"NBM_PartyCharactersToSpawn",
    L"NBM_EmployeeCharactersToSpawn", L"NBM_PoliceCharactersToSpawn", L"NBM_PartySpotCharactersToSpawn",
};

} // namespace

std::string PuppetLooks::for_player(core::PlayerId id, ReplicaSpawner& spawner, double now)
{
    if (!m_ready && !resolve(spawner, now))
    {
        return {};
    }
    return core::pick_puppet_look(m_usable, m_npc_classes, id);
}

void PuppetLooks::clear()
{
    m_ready = false;
    m_usable.clear();
    m_npc_classes.clear();
    m_singletons.clear();
}

bool PuppetLooks::resolve(ReplicaSpawner& spawner, double now)
{
    UObject* gs = m_singletons.find(L"GSSGameState", now);
    auto* const* manager_ptr = gs ? gs->GetValuePtrByPropertyNameInChain<UObject*>(STR("AIManager")) : nullptr;
    UObject* manager = manager_ptr ? *manager_ptr : nullptr;
    if (!manager)
    {
        return false;
    }
    for (const wchar_t* list : k_npc_lists)
    {
        const auto* arr = manager->GetValuePtrByPropertyNameInChain<RawArray>(list);
        if (!arr || !arr->data || arr->num <= 0 || arr->num > 1024)
        {
            continue;
        }
        const auto* entries = reinterpret_cast<const RawSoftPtr*>(arr->data);
        for (std::int32_t i = 0; i < arr->num; ++i)
        {
            m_npc_classes.insert(narrow(soft_ptr_path(entries[i])));
        }
    }
    for (const char* path : k_candidates)
    {
        if (spawner.load_class(path))
        {
            m_usable.emplace_back(path);
        }
    }
    std::size_t free = 0;
    for (const auto& look : m_usable)
    {
        free += m_npc_classes.contains(look) ? 0 : 1;
    }
    if (m_usable.empty())
    {
        m_usable.assign(std::begin(k_fallback), std::end(k_fallback));
        log_warn("game", "none of the player looks loaded; players look like customers");
    }
    else if (free == 0)
    {
        log_warn("game", "every player look is also an NPC's; players may look like customers");
    }
    log_info("game", std::format("{} player looks, {} not used by NPCs ({} NPC classes)", m_usable.size(), free,
                                 m_npc_classes.size()));
    m_ready = true;
    return true;
}

} // namespace gsscoop::game
