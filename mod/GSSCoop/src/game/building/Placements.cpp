#include "Placements.h"

#include "game/engine/ActorRead.h"
#include "game/engine/Log.h"

#include <cmath>
#include <Unreal/AActor.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// Native classes, subclasses included: every shop shelf (00_Stand_C and its children) and every movable
// decoration (Decoration_Base_C and its children).
constexpr const wchar_t* k_classes[] = {L"Shelf", L"DecorationBase"};

bool exists(UObject* obj)
{
    return obj && !obj->HasAnyInternalFlags(EInternalObjectFlags::PendingKill) && live_actor(obj);
}

bool flag_set(UObject* obj, const wchar_t* name)
{
    return read_bool_property(obj, name).value_or(false);
}

// The hand of the local player: a piece being placed is its handle actor, and the hammer holds the piece
// it is moving in EditedActor.
void busy_actors(UObject* pawn, UObject*& held, UObject*& edited)
{
    held = pawn ? actor_field(pawn, L"HandleActor") : nullptr;
    edited = held ? actor_field(held, L"EditedActor") : nullptr;
}

std::string world_prefix(UWorld* world)
{
    return world ? narrow(world->GetPathName()) + ":PersistentLevel." : std::string();
}

core::PieceSeen seen_of(UObject* actor, UObject* held, UObject* edited, const std::string& prefix)
{
    core::PieceSeen s;
    s.handle = handle_of(actor);
    s.record.piece_class = class_path(actor);
    read_pose(actor, s.record.pos, s.record.rot);
    s.record.from_level = actor->HasAnyFlags(RF_WasLoaded);
    s.settled =
        actor != held && actor != edited && !flag_set(actor, L"bIsGhost") && !flag_set(actor, L"bConstructionMode");
    s.persistent = !prefix.empty() && narrow(actor->GetPathName()).starts_with(prefix);
    return s;
}

bool child_of_piece(UClass* cls)
{
    for (; cls; cls = cls->GetSuperClass())
    {
        const auto name = cls->GetName();
        if (name == STR("Shelf") || name == STR("DecorationBase"))
        {
            return true;
        }
    }
    return false;
}

} // namespace

bool is_piece(UObject* obj)
{
    return is_a(obj, L"Shelf") || is_a(obj, L"DecorationBase");
}

bool is_decoration(UObject* obj)
{
    return is_a(obj, L"DecorationBase");
}

float distance_cm(const core::Vec3& a, const core::Vec3& b)
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

core::PieceSeen Placements::describe(UObject* actor, UWorld* world, UObject* pawn) const
{
    UObject* held = nullptr;
    UObject* edited = nullptr;
    busy_actors(pawn, held, edited);
    return seen_of(actor, held, edited, world_prefix(world));
}

std::vector<core::PieceSeen> Placements::scan(UWorld* world, UObject* pawn)
{
    m_actors.clear();
    UObject* held = nullptr;
    UObject* edited = nullptr;
    busy_actors(pawn, held, edited);
    const std::string prefix = world_prefix(world);
    std::vector<core::PieceSeen> out;
    for (const wchar_t* name : k_classes)
    {
        std::vector<UObject*> found;
        UObjectGlobals::FindAllOf(name, found);
        for (UObject* obj : found)
        {
            const core::EntityHandle h = handle_of(obj);
            if (!exists(obj) || m_actors.contains(h))
            {
                continue;
            }
            m_actors.emplace(h, FWeakObjectPtr(obj));
            out.push_back(seen_of(obj, held, edited, prefix));
        }
    }
    return out;
}

UObject* Placements::actor(core::EntityHandle handle) const
{
    auto it = m_actors.find(handle);
    UObject* obj = it == m_actors.end() ? nullptr : it->second.Get();
    return exists(obj) ? obj : nullptr;
}

void Placements::remember(UObject* actor)
{
    if (exists(actor))
    {
        m_actors.insert_or_assign(handle_of(actor), FWeakObjectPtr(actor));
    }
}

UObject* Placements::spawn(UWorld* world, const core::PieceRecord& record)
{
    if (!world)
    {
        return nullptr;
    }
    UObject* obj = m_spawner.spawn(world, record.piece_class, core::Pose{record.pos, record.rot, {}});
    remember(obj);
    return obj;
}

void Placements::place(core::EntityHandle handle, const core::Vec3& pos, const core::Rot3& rot)
{
    if (UObject* obj = actor(handle))
    {
        place_actor(obj, core::Pose{pos, rot, {}});
    }
}

void Placements::destroy(core::EntityHandle handle)
{
    auto it = m_actors.find(handle);
    if (it == m_actors.end())
    {
        return;
    }
    if (exists(it->second.Get()))
    {
        destroy_actor(it->second);
    }
    m_actors.erase(it);
}

bool Placements::placeable_class(const std::string& path)
{
    return core::plausible_piece_class(path) && child_of_piece(m_spawner.load_class(path));
}

} // namespace gsscoop::game
