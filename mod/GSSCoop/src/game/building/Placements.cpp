#include "Placements.h"

#include "core/Rotation.h"
#include "game/engine/ActorRead.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"

#include <cmath>
#include <format>
#include <map>
#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/World.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// Native classes, subclasses included: the three kinds the save keeps with a transform (FSavedShelves,
// FSavedDecorations, FSavedTrashBin), so the ones a player can move.
constexpr const wchar_t* k_classes[] = {L"Shelf", L"DecorationBase", L"TrashBin"};
// Details for this many pieces in the scan report.
constexpr std::size_t k_report_each = 8;

bool flag_set(UObject* obj, const wchar_t* name)
{
    return read_bool_property(obj, name).value_or(false);
}

// The hand of the local player: a piece being placed is its handle actor, and the hammer holds the piece
// it is moving in EditedActor.
void busy_actors(UObject* pawn, UObject*& held, UObject*& edited)
{
    static const Prop<UObject*> handle_actor{L"HandleActor", Miss::Quiet};
    static const Prop<UObject*> edited_actor{L"EditedActor", Miss::Quiet};
    held = pawn ? handle_actor.object(pawn) : nullptr;
    held = live_actor(held) ? held : nullptr;
    edited = held ? edited_actor.object(held) : nullptr;
    edited = live_actor(edited) ? edited : nullptr;
}

std::string world_prefix(UWorld* world)
{
    return world ? narrow(world->GetPathName()) + ":PersistentLevel." : std::string();
}

// bIsGhost and bConstructionMode are not used to decide: in game they stayed set on placed pieces.
std::string flags_of(UObject* actor)
{
    return std::format("ghost {}, construction {}", flag_set(actor, L"bIsGhost") ? 1 : 0,
                       flag_set(actor, L"bConstructionMode") ? 1 : 0);
}

std::string short_name(UObject* obj)
{
    return obj ? narrow(obj->GetClassPrivate()->GetName()) : std::string("nothing");
}

bool child_of_piece(UClass* cls)
{
    for (; cls; cls = cls->GetSuperClass())
    {
        const auto name = cls->GetName();
        if (name == STR("Shelf") || name == STR("DecorationBase") || name == STR("TrashBin"))
        {
            return true;
        }
    }
    return false;
}

} // namespace

bool is_piece(UObject* obj)
{
    return is_a(obj, L"Shelf") || is_a(obj, L"DecorationBase") || is_a(obj, L"TrashBin");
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

Placements::Known Placements::read_fixed(UObject* actor, const std::string& prefix)
{
    Known k;
    k.actor = FWeakObjectPtr(actor);
    k.piece_class = class_path(actor);
    k.from_level = actor->HasAnyFlags(RF_WasLoaded);
    k.persistent = !prefix.empty() && narrow(actor->GetPathName()).starts_with(prefix);
    return k;
}

core::PieceSeen Placements::seen_of(UObject* actor, UObject* held, UObject* edited, const Known& known) const
{
    core::PieceSeen s;
    s.handle = handle_of(actor);
    s.record.piece_class = known.piece_class;
    read_pose(actor, s.record.pos, s.record.rot);
    s.record.from_level = known.from_level;
    // In the player's hand or the hammer's, or still moving since the last scan: not put down yet.
    const bool steady = !known.posed || core::same_pose(known.pos, known.rot, s.record.pos, s.record.rot);
    s.settled = actor != held && actor != edited && steady;
    s.persistent = known.persistent;
    return s;
}

bool Placements::let_go(UObject* pawn)
{
    UObject* held = nullptr;
    UObject* edited = nullptr;
    busy_actors(pawn, held, edited);
    const bool released = (m_held_piece && held != m_held) || (m_edited && edited != m_edited);
    if (held != m_held)
    {
        m_held = held;
        m_held_piece = held && (is_piece(held) || is_a(held, L"PlaceableActor"));
    }
    m_edited = edited;
    return released;
}

core::PieceSeen Placements::describe(UObject* actor, UWorld* world, UObject* pawn) const
{
    UObject* held = nullptr;
    UObject* edited = nullptr;
    busy_actors(pawn, held, edited);
    const auto it = m_known.find(handle_of(actor));
    if (it != m_known.end() && it->second.actor.Get() == actor)
    {
        return seen_of(actor, held, edited, it->second);
    }
    return seen_of(actor, held, edited, read_fixed(actor, world_prefix(world)));
}

std::vector<core::PieceSeen> Placements::scan(UWorld* world, UObject* pawn)
{
    m_actors.clear();
    UObject* held = nullptr;
    UObject* edited = nullptr;
    busy_actors(pawn, held, edited);
    if (std::string prefix = world_prefix(world); prefix != m_prefix)
    {
        m_known.clear();
        m_prefix = std::move(prefix);
    }
    std::vector<core::PieceSeen> out;
    out.reserve(m_known.size());
    for (const wchar_t* name : k_classes)
    {
        std::vector<UObject*> found;
        find_all_of(name, found);
        for (UObject* obj : found)
        {
            const core::EntityHandle h = handle_of(obj);
            if (!live_actor(obj) || m_actors.contains(h))
            {
                continue;
            }
            m_actors.emplace(h, FWeakObjectPtr(obj));
            // The class path and the level it belongs to cost a string each to read, and a live actor
            // never changes them. A new actor at a freed address fails the weak pointer and is read afresh.
            auto [it, added] = m_known.try_emplace(h);
            if (added || it->second.actor.Get() != obj)
            {
                it->second = read_fixed(obj, m_prefix);
            }
            out.push_back(seen_of(obj, held, edited, it->second));
            it->second.posed = true;
            it->second.pos = out.back().record.pos;
            it->second.rot = out.back().record.rot;
        }
    }
    // Only pieces of this scan have a last pose: one that was gone for a scan starts over.
    std::erase_if(m_known, [this](const auto& kv) { return !m_actors.contains(kv.first); });
    return out;
}

std::vector<std::string> Placements::report(const std::vector<core::PieceSeen>& seen, UObject* pawn) const
{
    std::map<std::string, int> counts;
    for (const auto& s : seen)
    {
        ++counts[short_class_name(s.record.piece_class)];
    }
    std::string kinds;
    for (const auto& [name, n] : counts)
    {
        kinds += std::format("{}{} {}", kinds.empty() ? "" : ", ", n, name);
    }
    std::vector<std::string> lines{std::format("scan found {} pieces ({}); {}", seen.size(),
                                               kinds.empty() ? "none" : kinds, hand(pawn).value_or("hands empty"))};
    for (std::size_t i = 0; i < seen.size() && i < k_report_each; ++i)
    {
        const auto& s = seen[i];
        UObject* obj = actor(s.handle);
        lines.push_back(std::format(
            "  {} at ({:.0f}, {:.0f}, {:.0f}) {}: {}, {}, {}, {}", short_class_name(s.record.piece_class),
            s.record.pos.x, s.record.pos.y, s.record.pos.z, core::turn_text(s.record.rot),
            s.record.from_level ? "from a level" : "spawned", s.persistent ? "persistent level" : "sublevel",
            s.settled ? "settled" : "busy", obj ? flags_of(obj) : std::string("gone")));
    }
    return lines;
}

std::optional<std::string> Placements::hand(UObject* pawn) const
{
    UObject* held = nullptr;
    UObject* edited = nullptr;
    busy_actors(pawn, held, edited);
    if (edited)
    {
        return std::format("{} is editing {} ({}{})", short_name(held), short_name(edited), flags_of(edited),
                           is_piece(edited) ? "" : ", not a synced kind");
    }
    if (held && is_a(held, L"PlaceableActor"))
    {
        return std::format("holding {} ({}{})", short_name(held), flags_of(held),
                           is_piece(held) ? "" : ", not a synced kind");
    }
    return std::nullopt;
}

UObject* Placements::actor(core::EntityHandle handle) const
{
    auto it = m_actors.find(handle);
    UObject* obj = it == m_actors.end() ? nullptr : it->second.Get();
    return live_actor(obj) ? obj : nullptr;
}

void Placements::remember(UObject* actor)
{
    if (live_actor(actor))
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

std::optional<core::PieceRecord> Placements::place(core::EntityHandle handle, const core::Vec3& pos,
                                                   const core::Rot3& rot)
{
    UObject* obj = actor(handle);
    if (!obj)
    {
        return std::nullopt;
    }
    place_fixed_actor(obj, core::Pose{pos, rot, {}});
    core::PieceRecord after{class_path(obj), {}, {}, obj->HasAnyFlags(RF_WasLoaded)};
    read_pose(obj, after.pos, after.rot);
    return after;
}

void Placements::destroy(core::EntityHandle handle)
{
    auto it = m_actors.find(handle);
    if (it == m_actors.end())
    {
        return;
    }
    if (live_actor(it->second.Get()))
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
