#include "PuppetLooks.h"

#include "core/sync/PlayerStyles.h"
#include "core/sync/PuppetLookPick.h"
#include "game/engine/AssetLoads.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <Unreal/UObject.hpp>
#include <Unreal/World.hpp>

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

const Prop<UObject*> k_ai_manager{L"AIManager"};
// UAIManager's character lists (TArray<TSoftClassPtr<AAICharacterBase>>).
const ArrayLayout k_npc_lists[] = {
    {L"NormalCharactersToSpawn", sizeof(RawSoftPtr)},     {L"DeliveryCharactersToSpawn", sizeof(RawSoftPtr)},
    {L"PartyCharactersToSpawn", sizeof(RawSoftPtr)},      {L"EmployeeCharactersToSpawn", sizeof(RawSoftPtr)},
    {L"PoliceCharactersToSpawn", sizeof(RawSoftPtr)},     {L"PartySpotCharactersToSpawn", sizeof(RawSoftPtr)},
    {L"NBM_NormalCharactersToSpawn", sizeof(RawSoftPtr)}, {L"NBM_DeliveryCharactersToSpawn", sizeof(RawSoftPtr)},
    {L"NBM_PartyCharactersToSpawn", sizeof(RawSoftPtr)},  {L"NBM_EmployeeCharactersToSpawn", sizeof(RawSoftPtr)},
    {L"NBM_PoliceCharactersToSpawn", sizeof(RawSoftPtr)}, {L"NBM_PartySpotCharactersToSpawn", sizeof(RawSoftPtr)},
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
    UObject* const* manager_ptr = k_ai_manager.ptr(gs);
    UObject* manager = manager_ptr ? *manager_ptr : nullptr;
    if (!manager)
    {
        return false;
    }
    // Loading these on the game thread held it for up to 0.2 s, so they load in the background first.
    bool loaded = true;
    for (const auto& body : core::k_bodies)
    {
        loaded = class_ready(gs->GetWorld(), body.class_path, now) && loaded;
    }
    if (!loaded)
    {
        return false;
    }
    for (const ArrayLayout& list : k_npc_lists)
    {
        const RawArray* arr = list.array(manager);
        if (!arr || !arr->data || arr->num <= 0 || arr->num > 1024)
        {
            continue;
        }
        for (std::int32_t i = 0; i < arr->num; ++i)
        {
            m_npc_classes.insert(narrow(soft_ptr_path(*reinterpret_cast<const RawSoftPtr*>(list.entry(*arr, i)))));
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
