#include "PuppetLooks.h"

#include "core/sync/PlayerStyles.h"
#include "core/sync/PuppetLookPick.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::UObject;

// Used only if none of the candidates load: the looks players had before, which customers share.
constexpr const char* k_fallback[] = {
    "/Game/Blueprints/AICharacters/Customer_NBM_Ma_30.Customer_NBM_Ma_30_C",
    "/Game/Blueprints/AICharacters/Customer_NBM_FE_12.Customer_NBM_FE_12_C",
};

// UAIManager's character lists (TArray<TSoftClassPtr<AAICharacterBase>>).
constexpr const wchar_t* k_npc_lists[] = {
    L"NormalCharactersToSpawn",       L"DeliveryCharactersToSpawn",     L"PartyCharactersToSpawn",
    L"EmployeeCharactersToSpawn",     L"PoliceCharactersToSpawn",       L"PartySpotCharactersToSpawn",
    L"NBM_NormalCharactersToSpawn",   L"NBM_DeliveryCharactersToSpawn", L"NBM_PartyCharactersToSpawn",
    L"NBM_EmployeeCharactersToSpawn", L"NBM_PoliceCharactersToSpawn",   L"NBM_PartySpotCharactersToSpawn",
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

std::string PuppetLooks::chosen(std::uint8_t body, ReplicaSpawner& spawner, double now)
{
    const std::string path = core::body_class(body);
    if (path.empty() || (!m_ready && !resolve(spawner, now)))
    {
        return {};
    }
    const bool usable = std::find(m_usable.begin(), m_usable.end(), path) != m_usable.end();
    return usable && !m_npc_classes.contains(path) ? path : std::string{};
}

std::vector<std::string> PuppetLooks::player_only_classes(ReplicaSpawner& spawner, double now)
{
    std::vector<std::string> names;
    if (!m_ready && !resolve(spawner, now))
    {
        return names;
    }
    for (const auto& look : m_usable)
    {
        if (!m_npc_classes.contains(look))
        {
            names.push_back(look.substr(look.find_last_of('.') + 1));
        }
    }
    return names;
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
    // Older customer models and the bare base bodies, which the AI manager's lists mostly don't name. Ones the
    // game can spawn are only used when nothing else is left; ones that don't load are skipped.
    for (const auto& body : core::k_bodies)
    {
        if (spawner.load_class(body.class_path))
        {
            m_usable.emplace_back(body.class_path);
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
