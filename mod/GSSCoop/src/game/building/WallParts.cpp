#include "WallParts.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"
#include "WallLayout.h"
#include "Walls.h"

#include <cstdint>
#include <cstring>
#include <format>
#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;
using namespace wall;

std::string soft_path_text(const RawSoftPath* soft)
{
    if (!soft)
    {
        return {};
    }
    FName name;
    std::memcpy(&name, soft->asset_path, sizeof(name));
    const std::string path = narrow(name.ToString());
    return path == "None" ? std::string() : path;
}

// The path's name as a number: equal while the path is the same.
std::uint64_t soft_path_bits(const RawSoftPath* soft)
{
    std::uint64_t bits = 0;
    if (soft)
    {
        std::memcpy(&bits, soft->asset_path, sizeof(bits));
    }
    return bits;
}

UObject* hammer_of(UObject* pawn)
{
    UObject* held = pawn ? k_handle_actor.object(pawn) : nullptr;
    return held && is_a(held, L"Hammer") ? held : nullptr;
}

} // namespace

bool WallParts::check_layout(std::string_view system)
{
    return game::check_layout(system, k_layout);
}

void WallParts::clear()
{
    m_cache.clear();
    m_seen.clear();
    m_seen_versions.clear();
    m_last_edited = FWeakObjectPtr();
    m_last_slot.clear();
}

const WallParts::Cached& WallParts::describe(UObject* wall)
{
    Cached& c = m_cache[handle_of(wall)];
    if (c.weak.Get() != wall)
    {
        c.weak = FWeakObjectPtr(wall);
        c.slot = read_string(k_original_path.ptr(wall));
        if (c.slot.empty())
        {
            c.slot = narrow(wall->GetPathName());
        }
        c.changed = k_type_edited.get(wall).value_or(false);
        c.look.part_class = class_path(wall);
        c.look.mesh.clear();
        c.mesh = nullptr;
        c.material0 = ~std::uint64_t{0};
        c.material1 = ~std::uint64_t{0};
        c.version = ++m_versions;
    }
    // Scanned twice a second for every wall: the paths are only built when what they come from changed.
    UObject* component = k_main_mesh.object(wall);
    UObject* mesh = component ? field_object(component, STR("StaticMesh")) : nullptr;
    if (mesh != c.mesh)
    {
        c.mesh = mesh;
        c.look.mesh = mesh ? narrow(mesh->GetPathName()) : std::string();
        c.version = ++m_versions;
    }
    const RawSoftPath* material0 = k_material0.ptr(wall);
    if (const std::uint64_t bits = soft_path_bits(material0); bits != c.material0)
    {
        c.material0 = bits;
        c.look.material0 = soft_path_text(material0);
        c.version = ++m_versions;
    }
    const RawSoftPath* material1 = k_material1.ptr(wall);
    if (const std::uint64_t bits = soft_path_bits(material1); bits != c.material1)
    {
        c.material1 = bits;
        c.look.material1 = soft_path_text(material1);
        c.version = ++m_versions;
    }
    return c;
}

const std::vector<core::WallSeen>& WallParts::scan(UObject* pawn)
{
    std::vector<UObject*> found;
    find_all_of(STR("CustomizationHousePart"), found);
    UObject* hammer = hammer_of(pawn);
    UObject* preview = hammer ? k_preview_wall.object(hammer) : nullptr;
    std::size_t count = 0;
    for (UObject* wall : found)
    {
        if (!live_actor(wall) || wall == preview)
        {
            continue;
        }
        const Cached& c = describe(wall);
        const core::EntityHandle handle = handle_of(wall);
        if (count == m_seen.size())
        {
            m_seen.emplace_back();
            m_seen_versions.push_back(0);
        }
        // The game lists its walls in the same order from scan to scan, so most entries are already right.
        if (m_seen[count].handle != handle || m_seen_versions[count] != c.version)
        {
            m_seen[count] = core::WallSeen{c.slot, handle, c.changed, c.look};
            m_seen_versions[count] = c.version;
        }
        ++count;
    }
    m_seen.resize(count);
    m_seen_versions.resize(count);
    std::erase_if(m_cache, [](const auto& e) { return !e.second.weak.Get(); });
    return m_seen;
}

UObject* WallParts::actor(core::EntityHandle handle) const
{
    auto it = m_cache.find(handle);
    UObject* obj = it == m_cache.end() ? nullptr : it->second.weak.Get();
    return live_actor(obj) ? obj : nullptr;
}

std::optional<std::string> WallParts::edited_slot(UObject* pawn)
{
    UObject* hammer = hammer_of(pawn);
    UObject* wall = hammer ? k_edited_wall.object(hammer) : nullptr;
    if (!wall || !live_actor(wall))
    {
        return std::nullopt;
    }
    if (m_last_edited.Get() != wall)
    {
        m_last_edited = FWeakObjectPtr(wall);
        m_last_slot = describe(wall).slot;
    }
    return m_last_slot;
}

std::set<std::string> WallParts::busy(UObject* pawn)
{
    std::set<std::string> out;
    if (auto slot = edited_slot(pawn))
    {
        out.insert(std::move(*slot));
    }
    return out;
}

core::WallLook WallParts::look_with_paint(UObject* wall)
{
    core::WallLook look = describe(wall).look;
    for (auto& [side, paint] : wall_paint(wall))
    {
        look.sides.push_back(core::WallSidePaint{side, std::move(paint)});
    }
    return look;
}

std::string short_slot(const std::string& slot)
{
    const auto dot = slot.rfind('.');
    return dot == std::string::npos ? slot : slot.substr(dot + 1);
}

std::string part_text(const core::WallLook& look)
{
    return std::format("{} ({})", short_class_name(look.part_class), short_class_name(look.mesh));
}

} // namespace gsscoop::game
