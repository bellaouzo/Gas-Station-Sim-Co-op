#include "HammerEdits.h"

#include "core/sync/HammerEditSync.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"
#include "MapUnlocks.h"

#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FMemory.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

const Prop<UObject*> k_handle_actor{L"HandleActor"};
const Prop<std::uint8_t> k_editing_type{L"EditingType"};
const Prop<UObject*> k_edited_floor{L"EditedFloor"};
const Prop<UObject*> k_edited_cash_shop{L"EditedCashShop"};
const Prop<UObject*> k_central_shop{L"CentralShop"};
const Prop<FName> k_roof_level{L"RoofLevelName"};

const LayoutTable k_layout{"hammer edits",
                           {{L"/Script/GSS2.Hammer", {&k_editing_type, &k_edited_floor, &k_edited_cash_shop}},
                            {L"/Script/GSS2.GSSCharacterBase", {&k_handle_actor}},
                            {L"/Script/GSS2.GSSGameState", {&k_central_shop}},
                            {L"/Script/GSS2.CentralShop", {&k_roof_level}}}};

UObject* gameplay_statics()
{
    return find_object_as<UObject>(STR("/Script/Engine.Default__GameplayStatics"));
}

bool has_tag(UObject* actor, const char* tag)
{
    FunctionCall has(actor, STR("ActorHasTag"));
    return has.set<FName>("Tag", FName(widen(tag).c_str(), FNAME_Add)) && has.invoke() &&
           has.get<bool>("ReturnValue").value_or(false);
}

// The hammer keeps pointing at the floor it edited last, and this is asked every frame it is in the hand,
// so the answer for that one actor is kept. An actor's tags don't change while it lives.
std::optional<std::uint8_t> floor_kind(UObject* actor)
{
    static FWeakObjectPtr last;
    static std::optional<std::uint8_t> last_kind;
    if (last.Get() == actor)
    {
        return last_kind;
    }
    last = FWeakObjectPtr(actor);
    last_kind.reset();
    for (std::uint8_t kind = 0; kind < core::k_floor_kinds && !last_kind; ++kind)
    {
        if (has_tag(actor, core::floor_tag(kind)))
        {
            last_kind = kind;
        }
    }
    return last_kind;
}

UObject* floor_mesh(UObject* actor)
{
    static UObject* cls = find_object(STR("/Script/Engine.StaticMeshComponent"));
    FunctionCall get(actor, STR("GetComponentByClass"));
    if (!cls || !get.set<UObject*>("ComponentClass", cls) || !get.invoke())
    {
        return nullptr;
    }
    return get.get<UObject*>("ReturnValue").value_or(nullptr);
}

std::vector<UObject*> tagged_actors(UObject* context, const char* tag)
{
    std::vector<UObject*> out;
    FunctionCall all(gameplay_statics(), STR("GetAllActorsWithTag"));
    if (!all.set<UObject*>("WorldContextObject", context) ||
        !all.set<FName>("Tag", FName(widen(tag).c_str(), FNAME_Add)) || !all.invoke())
    {
        return out;
    }
    const RawArray found = all.get<RawArray>("OutActors").value_or(RawArray{});
    for (std::int32_t i = 0; found.data && i < found.num; ++i)
    {
        UObject* actor = reinterpret_cast<UObject**>(found.data)[i];
        if (live_actor(actor))
        {
            out.push_back(actor);
        }
    }
    if (found.data && GMalloc && *GMalloc)
    {
        (*GMalloc)->Free(found.data);
    }
    return out;
}

} // namespace

bool HammerEdits::check_layout(std::string_view system)
{
    return game::check_layout(system, k_layout);
}

void HammerEdits::clear()
{
    m_streams.reset();
    m_game_state = FWeakObjectPtr();
    m_floors = {};
    m_floor_scan.reset();
}

HammerOpen hammer_open(UObject* pawn)
{
    HammerOpen out;
    UObject* hammer = pawn ? k_handle_actor.object(pawn) : nullptr;
    if (!hammer || !is_a(hammer, L"Hammer"))
    {
        return out;
    }
    out.edit = static_cast<HammerEdit>(k_editing_type.get(hammer).value_or(0));
    if (out.edit == HammerEdit::Wall)
    {
        // EditedFloor is left behind when the menu closes, so a wall opened later still shows the last floor.
        out.floor_actor = k_edited_floor.object(hammer);
        out.floor = out.floor_actor ? floor_kind(out.floor_actor) : std::nullopt;
    }
    else if (out.edit == HammerEdit::Queue)
    {
        out.cash_desk = k_edited_cash_shop.object(hammer);
    }
    return out;
}

HammerOpen HammerEdits::open(UObject* pawn)
{
    HammerOpen out = hammer_open(pawn);
    if (out.floor)
    {
        m_floors[*out.floor].last_opened = FWeakObjectPtr(out.floor_actor);
    }
    return out;
}

UObject* HammerEdits::game_state()
{
    if (UObject* gs = m_game_state.Get())
    {
        return gs;
    }
    UObject* gs = find_first_of(L"GSSGameState");
    m_game_state = FWeakObjectPtr(gs);
    return gs;
}

std::optional<std::string> HammerEdits::roof(double)
{
    UObject* shop = k_central_shop.object(game_state());
    const auto name = shop ? k_roof_level.get(shop) : std::nullopt;
    if (!name)
    {
        return std::nullopt;
    }
    std::string text = narrow(name->ToString());
    if (text.empty() || text == "None")
    {
        return std::nullopt;
    }
    return text;
}

bool HammerEdits::set_roof(const std::string& level, double now, std::string& why)
{
    UObject* gs = game_state();
    UObject* shop = k_central_shop.object(gs);
    const auto old = roof(now);
    if (!shop)
    {
        why = "no central shop";
        return false;
    }
    if (!m_streams.apply(level, core::StreamState{true, true}, now))
    {
        why = "no streaming level " + level;
        return false;
    }
    if (old && *old != level)
    {
        m_streams.apply(*old, core::StreamState{false, false}, now);
        MapUnlocks::remove(gs, *old);
    }
    if (!MapUnlocks::add(gs, level))
    {
        log_warn("hammer", std::format("roof {} is shown, but UnlockedMaps didn't take it", level));
    }
    k_roof_level.set(shop, FName(widen(level).c_str(), FNAME_Add));
    return true;
}

void HammerEdits::rescan_floors(double now)
{
    if (!m_floor_scan.due(now))
    {
        return;
    }
    UObject* gs = game_state();
    for (std::uint8_t kind = 0; kind < core::k_floor_kinds; ++kind)
    {
        auto& floors = m_floors[kind].actors;
        floors.clear();
        if (gs)
        {
            for (UObject* actor : tagged_actors(gs, core::floor_tag(kind)))
            {
                floors.emplace_back(actor);
            }
        }
    }
}

std::vector<UObject*> HammerEdits::floor_actors(std::uint8_t kind, double now)
{
    rescan_floors(now);
    std::vector<UObject*> out;
    for (const auto& weak : m_floors[kind].actors)
    {
        if (UObject* actor = weak.Get())
        {
            out.push_back(actor);
        }
    }
    return out;
}

std::optional<std::string> HammerEdits::floor(std::uint8_t kind, double now)
{
    if (kind >= core::k_floor_kinds)
    {
        return std::nullopt;
    }
    UObject* actor = m_floors[kind].last_opened.Get();
    if (!actor)
    {
        const auto all = floor_actors(kind, now);
        actor = all.empty() ? nullptr : all.back();
    }
    UObject* mesh = actor ? floor_mesh(actor) : nullptr;
    FunctionCall get(mesh, STR("GetMaterial"));
    if (!mesh || !get.set<std::int32_t>("ElementIndex", 0) || !get.invoke())
    {
        return std::nullopt;
    }
    UObject* material = get.get<UObject*>("ReturnValue").value_or(nullptr);
    if (!material)
    {
        return std::nullopt;
    }
    return narrow(material->GetPathName());
}

bool HammerEdits::set_floor(std::uint8_t kind, const std::string& material, double now, std::string& why)
{
    UObject* mat = kind < core::k_floor_kinds ? find_or_load_object(material) : nullptr;
    if (!mat || !is_a(mat, L"MaterialInterface"))
    {
        why = "no material " + material;
        return false;
    }
    std::size_t done = 0;
    for (UObject* actor : floor_actors(kind, now))
    {
        UObject* mesh = floor_mesh(actor);
        FunctionCall set(mesh, STR("SetMaterial"));
        if (mesh && set.set<std::int32_t>("ElementIndex", 0) && set.set<UObject*>("Material", mat) && set.invoke())
        {
            ++done;
        }
    }
    if (done == 0)
    {
        why = std::string("no floor tagged ") + core::floor_tag(kind);
        return false;
    }
    return true;
}

} // namespace gsscoop::game
