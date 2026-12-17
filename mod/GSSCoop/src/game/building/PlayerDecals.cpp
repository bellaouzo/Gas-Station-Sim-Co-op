#include "PlayerDecals.h"

#include "core/sync/PlayerDecalSync.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <unordered_set>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FMemory.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

struct RawString
{
    const wchar_t* data;
    std::int32_t num; // characters including the terminator
    std::int32_t max;
};
static_assert(sizeof(RawString) == 0x10);

struct RawColour
{
    float r, g, b, a;
};

// FSavedPlayerDecals (GSS2.hpp), 0x100, with FSavedDefaultActor (0x70) at its start.
struct RawSavedDecal
{
    UObject* actor_class;
    std::uint8_t pad0[8];
    RawTransform transform;
    RawString path;
    std::uint8_t loaded;
    std::uint8_t pad1[7];
    RawArray tags;
    std::uint8_t pad2[8];
    std::int32_t sort_order;
    std::uint8_t pad3[4];
    RawString text;
    RawColour colour1;
    RawColour colour2;
    RawColour colour3;
    core::Vec3 wall;
    std::uint8_t preview;
    std::uint8_t cleaned;
    std::uint8_t pad4[10];
    RawTransform component;
};
static_assert(sizeof(RawSavedDecal) == 0x100);
static_assert(offsetof(RawSavedDecal, transform) == 0x10 && offsetof(RawSavedDecal, tags) == 0x58);
static_assert(offsetof(RawSavedDecal, sort_order) == 0x70 && offsetof(RawSavedDecal, text) == 0x78);
static_assert(offsetof(RawSavedDecal, wall) == 0xB8 && offsetof(RawSavedDecal, preview) == 0xC4);
static_assert(offsetof(RawSavedDecal, component) == 0xD0);

const ArrayLayout k_saved_decals{L"SavedPlayerDecals",
                                 sizeof(RawSavedDecal),
                                 {{L"SavedDefaultActor", 0x0, 0x70},
                                  {L"SortOrder", 0x70, 4},
                                  {L"DecalText", 0x78, sizeof(RawString)},
                                  {L"DecalColor", 0x88, sizeof(RawColour)},
                                  {L"DecalColor2", 0x98, sizeof(RawColour)},
                                  {L"DecalColor3", 0xA8, sizeof(RawColour)},
                                  {L"WallLocation", 0xB8, sizeof(core::Vec3)},
                                  {L"bPreview", 0xC4, 1},
                                  {L"bCleaned", 0xC5, 1},
                                  {L"SavedDecalComponentTransform", 0xD0, sizeof(RawTransform)}}};
const Prop<bool> k_preview{L"bPreview"};
const Prop<UObject*> k_preview_decal{L"PreviewDecal"};
const LayoutTable k_layout{"airbrush stickers",
                           {{L"/Script/GSS2.GSSSaveGame", {&k_saved_decals}},
                            {L"/Script/GSS2.DecalToPaint", {&k_preview}},
                            {L"/Script/GSS2.DecalSprayingTool", {&k_preview_decal}}}};

bool exists(UObject* obj)
{
    return live_actor(obj) && !actor_hidden(obj);
}

// Junkyard wrecks keep their stickers with the wreck (FSavedCarWreck.AddedDecals), not with the station.
bool on_wreck(UObject* decal)
{
    FunctionCall get(decal, STR("GetAttachParentActor"));
    UObject* parent = get.invoke() ? get.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    return parent && is_a(parent, L"JunkyardCarWreck");
}

// The sticker that follows the airbrush's aim before it is sprayed, on any airbrush in the world.
std::unordered_set<UObject*> previews()
{
    std::unordered_set<UObject*> out;
    std::vector<UObject*> tools;
    find_all_of(STR("DecalSprayingTool"), tools);
    for (UObject* tool : tools)
    {
        if (UObject* preview = live_actor(tool) ? k_preview_decal.object(tool) : nullptr)
        {
            out.insert(preview);
        }
    }
    return out;
}

std::string read_string(const RawString& s)
{
    if (!s.data || s.num <= 1)
    {
        return {};
    }
    return narrow(std::wstring_view(s.data, static_cast<std::size_t>(s.num - 1)));
}

RawString string_of(const std::wstring& text)
{
    if (text.empty())
    {
        return RawString{nullptr, 0, 0};
    }
    const auto n = static_cast<std::int32_t>(text.size() + 1);
    return RawString{text.c_str(), n, n};
}

void free_engine(const void* data)
{
    if (data && GMalloc && *GMalloc)
    {
        (*GMalloc)->Free(const_cast<void*>(data));
    }
}

core::DecalTransform transform_of(const RawTransform& t)
{
    core::DecalTransform out;
    out.qx = t.rotation[0];
    out.qy = t.rotation[1];
    out.qz = t.rotation[2];
    out.qw = t.rotation[3];
    out.pos = core::Vec3{t.translation[0], t.translation[1], t.translation[2]};
    out.scale = core::Vec3{t.scale[0], t.scale[1], t.scale[2]};
    return out;
}

RawTransform raw_of(const core::DecalTransform& t)
{
    RawTransform out;
    out.rotation[0] = t.qx;
    out.rotation[1] = t.qy;
    out.rotation[2] = t.qz;
    out.rotation[3] = t.qw;
    out.translation[0] = t.pos.x;
    out.translation[1] = t.pos.y;
    out.translation[2] = t.pos.z;
    out.scale[0] = t.scale.x;
    out.scale[1] = t.scale.y;
    out.scale[2] = t.scale.z;
    return out;
}

core::DecalColour colour_of(const RawColour& c)
{
    return core::DecalColour{c.r, c.g, c.b, c.a};
}

RawColour raw_of(const core::DecalColour& c)
{
    return RawColour{c.r, c.g, c.b, c.a};
}

core::PlayerDecalLook look_of(const RawSavedDecal& raw)
{
    core::PlayerDecalLook look;
    if (raw.actor_class)
    {
        look.decal_class = narrow(raw.actor_class->GetPathName());
    }
    look.actor = transform_of(raw.transform);
    look.component = transform_of(raw.component);
    look.sort_order = raw.sort_order;
    look.text = read_string(raw.text);
    look.colour1 = colour_of(raw.colour1);
    look.colour2 = colour_of(raw.colour2);
    look.colour3 = colour_of(raw.colour3);
    look.wall = raw.wall;
    look.loaded = raw.loaded != 0;
    look.cleaned = raw.cleaned != 0;
    return look;
}

} // namespace

std::string sticker_text(const core::PlayerDecalLook& look)
{
    std::string out = short_class_name(look.decal_class);
    if (!look.text.empty())
    {
        out += std::format(" \"{}\"", look.text);
    }
    return out;
}

bool PlayerDecals::check_layout(std::string_view system)
{
    m_layout_ok = game::check_layout(system, k_layout);
    return m_layout_ok;
}

std::vector<core::LitterSeen> PlayerDecals::scan(const Named& named)
{
    m_actors.clear();
    const auto aiming = previews();
    std::unordered_map<core::EntityHandle, Kept> kept;
    std::vector<core::LitterSeen> out;
    std::vector<UObject*> found;
    find_all_of(STR("DecalToPaint"), found);
    for (UObject* obj : found)
    {
        const core::EntityHandle h = handle_of(obj);
        if (!exists(obj) || m_actors.contains(h) || aiming.contains(obj) || k_preview.get(obj).value_or(true))
        {
            continue;
        }
        const auto old = m_kept.find(h);
        if (named && old != m_kept.end() && old->second.actor.Get() == obj && named(h))
        {
            m_actors.emplace(h, FWeakObjectPtr(obj));
            out.push_back(old->second.seen);
            kept.insert(m_kept.extract(old));
            continue;
        }
        if (const auto wreck = m_on_wreck.find(h); wreck != m_on_wreck.end() && wreck->second.Get() == obj)
        {
            continue;
        }
        if (on_wreck(obj))
        {
            m_on_wreck.insert_or_assign(h, FWeakObjectPtr(obj));
            continue;
        }
        m_actors.emplace(h, FWeakObjectPtr(obj));
        out.push_back(core::LitterSeen{h, core::place_of(class_path(obj), actor_location(obj)), true});
        if (named)
        {
            kept.emplace(h, Kept{FWeakObjectPtr(obj), out.back()});
        }
    }
    m_kept = std::move(kept);
    std::erase_if(m_on_wreck, [](const auto& kv) { return !kv.second.Get(); });
    return out;
}

UObject* PlayerDecals::actor(core::EntityHandle handle) const
{
    const auto it = m_actors.find(handle);
    UObject* obj = it == m_actors.end() ? nullptr : it->second.Get();
    return exists(obj) ? obj : nullptr;
}

std::optional<core::PlayerDecalLook> PlayerDecals::read(UObject* decal)
{
    UObject* instance = m_layout_ok && decal ? find_first_of(STR("GSSGameInstance")) : nullptr;
    FunctionCall create(instance, STR("CreateSavedDecalData"));
    if (!instance || !create.set<UObject*>("DecalActor", decal) || !create.invoke())
    {
        return std::nullopt;
    }
    const auto raw = create.get<RawSavedDecal>("ReturnValue");
    if (!raw)
    {
        return std::nullopt;
    }
    core::PlayerDecalLook look = look_of(*raw);
    // The return value is never destroyed (FunctionCall), so what the engine allocated for it is freed here.
    free_engine(raw->path.data);
    free_engine(raw->text.data);
    free_engine(raw->tags.data);
    if (look.decal_class.empty())
    {
        look.decal_class = class_path(decal);
    }
    if (!look.valid())
    {
        return std::nullopt;
    }
    return look;
}

UObject* PlayerDecals::spawn(const core::PlayerDecalLook& look)
{
    UObject* instance = m_layout_ok ? find_first_of(STR("GSSGameInstance")) : nullptr;
    UClass* cls = instance ? m_spawner.load_class(look.decal_class) : nullptr;
    if (!cls)
    {
        return nullptr;
    }
    const std::wstring text = widen(look.text);
    RawSavedDecal raw{};
    raw.actor_class = cls;
    raw.transform = raw_of(look.actor);
    raw.loaded = look.loaded ? 1 : 0;
    raw.sort_order = look.sort_order;
    raw.text = string_of(text);
    raw.colour1 = raw_of(look.colour1);
    raw.colour2 = raw_of(look.colour2);
    raw.colour3 = raw_of(look.colour3);
    raw.wall = look.wall;
    raw.cleaned = look.cleaned ? 1 : 0;
    raw.component = raw_of(look.component);
    // The native reads the entry and copies what it keeps; the entry and its text stay this function's.
    const RawArray list{reinterpret_cast<std::uint8_t*>(&raw), 1, 1};
    FunctionCall load(instance, STR("LoadPlayerDecals"));
    if (!load.set<RawArray>("DecalsToLoad", list) || !load.set<bool>("bDeleteOldDecals", false) || !load.invoke())
    {
        return nullptr;
    }
    const RawArray made = load.get<RawArray>("ReturnValue").value_or(RawArray{});
    UObject* decal = made.data && made.num > 0 ? *reinterpret_cast<UObject**>(made.data) : nullptr;
    free_engine(made.data);
    if (!exists(decal))
    {
        return nullptr;
    }
    m_actors.emplace(handle_of(decal), FWeakObjectPtr(decal));
    return decal;
}

void PlayerDecals::destroy(core::EntityHandle handle)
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

} // namespace gsscoop::game
