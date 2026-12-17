#include "DecalDesignShare.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/session/SaveLoad.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <format>
#include <optional>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FMemory.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "decals";
constexpr const char* k_table = "/Game/DLC001_Customization/Blueprints/Tools/DecalTool/DT_Decals.DT_Decals";
// More than the data table's rows; a longer list is a bad read.
constexpr std::int32_t k_max_read = 4096;

// FSavedFavouritePlayerDecals: the row name, its EDecalUnlockType, the favourite flag.
struct RawDesign
{
    std::uint8_t name[8];
    std::uint8_t type;
    std::uint8_t favourite;
    std::uint8_t pad[2];
};
static_assert(sizeof(RawDesign) == 0xC);

// FSavedPickedDecal, with the bought designs first. Decal_Slot_C's buy adds to this array straight from its
// bytecode (Array_AddUnique), and IsPlayerDecalUnblocked looks only here.
struct RawPicked
{
    RawArray designs;
    std::uint8_t rest[0xB0];
};
static_assert(sizeof(RawPicked) == 0xC0);

const Prop<RawPicked> k_picked{L"SavedPickedDecal", {{L"SavedFavouritePlayerDecals", 0x0, sizeof(RawArray)}}};
const ArrayLayout k_designs{L"SavedFavouritePlayerDecals",
                            sizeof(RawDesign),
                            {{L"SavedUnlockedDecals", 0x0, 8}, {L"DecalType", 0x8, 1}, {L"bFavourite", 0x9, 1}}};
const LayoutTable k_layout{"sticker designs", {{L"/Script/GSS2.GSSGameState", {&k_picked}}}};

bool check_designs_layout()
{
    bool ok = check_layout(k_system, k_layout);
    core::LayoutReport report("sticker designs");
    UObject* entry = find_object(std::wstring_view(L"/Script/GSS2.SavedPickedDecal"));
    if (!entry || !entry->IsA<UScriptStruct>())
    {
        report.add("struct SavedPickedDecal is gone");
    }
    else
    {
        k_designs.report(static_cast<UScriptStruct*>(entry), report);
    }
    if (!report.ok())
    {
        log_error(k_system, report.line());
    }
    return ok && report.ok();
}

RawArray* designs_of(UObject* state)
{
    RawPicked* picked = k_picked.ptr(state);
    RawArray* a = picked ? &picked->designs : nullptr;
    if (!a || a->num < 0 || a->num > k_max_read || a->num > a->max || (a->num > 0 && !a->data))
    {
        return nullptr;
    }
    return a;
}

std::optional<std::vector<core::DecalDesign>> read_designs(UObject* state)
{
    const RawArray* a = designs_of(state);
    if (!a)
    {
        return std::nullopt;
    }
    std::vector<core::DecalDesign> out;
    for (std::int32_t i = 0; i < a->num; ++i)
    {
        const auto* raw = reinterpret_cast<const RawDesign*>(k_designs.entry(*a, i));
        FName name;
        std::memcpy(&name, raw->name, sizeof(name));
        out.push_back(core::DecalDesign{narrow(name.ToString()), raw->type});
    }
    return out;
}

// What the picker's buy does: the design at the end, not a favourite. The engine's allocator grows the array,
// since the engine frees it later.
bool append_design(UObject* state, const core::DecalDesign& design)
{
    RawArray* a = designs_of(state);
    if (!a || a->num >= k_max_read)
    {
        return false;
    }
    if (a->num >= a->max)
    {
        if (!GMalloc || !*GMalloc)
        {
            return false;
        }
        const std::int32_t grown = std::max(a->max * 2, a->num + 4);
        void* data = (*GMalloc)->Realloc(a->data, static_cast<std::size_t>(grown) * sizeof(RawDesign), 8);
        if (!data)
        {
            return false;
        }
        a->data = static_cast<std::uint8_t*>(data);
        a->max = grown;
    }
    RawDesign raw{};
    const FName name(widen(design.name).c_str(), FNAME_Add);
    std::memcpy(raw.name, &name, sizeof(name));
    raw.type = design.type;
    std::memcpy(k_designs.entry(*a, a->num), &raw, sizeof(raw));
    ++a->num;
    return true;
}

// nullopt when the data table can't be asked
std::optional<bool> is_design_row(const std::string& row)
{
    UObject* table = find_or_load_object(k_table);
    UObject* library = find_object(std::wstring_view(L"/Script/Engine.Default__DataTableFunctionLibrary"));
    if (!table || !library || !is_a(table, L"DataTable"))
    {
        return std::nullopt;
    }
    const FName name(widen(row).c_str(), FNAME_Find);
    if (name.IsNone())
    {
        return false;
    }
    FunctionCall exists(library, STR("DoesDataTableRowExist"));
    if (!exists.set<UObject*>("Table", table) || !exists.set<FName>("RowName", name) || !exists.invoke())
    {
        return std::nullopt;
    }
    return exists.get<bool>("ReturnValue");
}

} // namespace

void DecalDesignShare::routes(SyncRouter& router)
{
    router.on<core::DecalDesignBoughtMsg>([this](SyncContext& ctx, core::PlayerId from,
                                                 const core::DecalDesignBoughtMsg& m) { on_report(ctx, from, m); });
    router.on<core::DecalDesignsMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::DecalDesignsMsg& m) { on_list(ctx, m); });
}

void DecalDesignShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_running = check_designs_layout();
}

void DecalDesignShare::stop()
{
    SyncSystem::stop();
    m_sync.reset();
    m_singletons.clear();
    m_based_on = FWeakObjectPtr();
    m_failed.clear();
    m_poll.reset();
    m_added = 0;
}

UObject* DecalDesignShare::game_state(double now)
{
    // A save still loading would replace the list, and its designs would look bought.
    return game_instance_loading() == true ? nullptr : m_singletons.find(L"GSSGameState", now);
}

void DecalDesignShare::tick(SyncContext& ctx)
{
    if (!m_running || (m_role == core::Role::Client && !ctx.session.active()) || !m_poll.due(ctx.now))
    {
        return;
    }
    UObject* state = game_state(ctx.now);
    const auto here = state ? read_designs(state) : std::nullopt;
    if (!here)
    {
        return;
    }
    if (!m_sync.based() || m_based_on.Get() != state)
    {
        m_sync.rebase(*here);
        m_based_on = FWeakObjectPtr(state);
        log_info(k_system, std::format("{} sticker designs unlocked here", here->size()));
    }
    else
    {
        bought_here(ctx, m_sync.bought_here(*here));
    }
    apply(state, *here);
}

void DecalDesignShare::bought_here(SyncContext& ctx, const std::vector<core::DecalDesign>& fresh)
{
    bool changed = false;
    for (const core::DecalDesign& design : fresh)
    {
        if (m_role == core::Role::Client)
        {
            ctx.out.to_host(core::DecalDesignBoughtMsg{design});
            log_info(k_system,
                     std::format("this player bought sticker design {}; asking the host to keep it", design.name));
        }
        else if (m_sync.add(design))
        {
            changed = true;
            log_info(k_system, std::format("this player bought sticker design {}; sent to everyone", design.name));
        }
    }
    if (changed)
    {
        ctx.out.broadcast(core::DecalDesignsMsg{m_sync.session()});
    }
}

void DecalDesignShare::on_report(SyncContext& ctx, core::PlayerId from, const core::DecalDesignBoughtMsg& msg)
{
    if (!m_running || m_role != core::Role::Host)
    {
        return;
    }
    const std::string& name = msg.design.name;
    if (!m_sync.in_session(name) && is_design_row(name) == false)
    {
        log_warn(k_system,
                 std::format("player {} bought sticker design {}, which isn't a design here; ignored", from, name));
        return;
    }
    if (!m_sync.add(msg.design))
    {
        return;
    }
    log_info(k_system, std::format("player {} bought sticker design {}; unlocked for everyone", from, name));
    apply_now(ctx.now);
    ctx.out.broadcast(core::DecalDesignsMsg{m_sync.session()});
}

void DecalDesignShare::on_list(SyncContext& ctx, const core::DecalDesignsMsg& msg)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    if (m_sync.receive(msg.designs))
    {
        apply_now(ctx.now);
    }
}

void DecalDesignShare::apply_now(double now)
{
    UObject* state = game_state(now);
    const auto here = state ? read_designs(state) : std::nullopt;
    if (here && m_sync.based() && m_based_on.Get() == state)
    {
        apply(state, *here);
    }
}

void DecalDesignShare::apply(UObject* state, const std::vector<core::DecalDesign>& here)
{
    for (const core::DecalDesign& design : m_sync.missing(here))
    {
        if (append_design(state, design))
        {
            m_sync.applied(design);
            ++m_added;
            log_info(k_system, std::format("sticker design {} unlocked here; another player bought it", design.name));
        }
        else if (m_failed.insert(design.name).second)
        {
            log_warn(k_system, std::format("could not unlock sticker design {} here", design.name));
        }
    }
}

void DecalDesignShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running || m_sync.session().empty())
    {
        return;
    }
    ctx.out.to_player(id, core::DecalDesignsMsg{m_sync.session()});
    log_info(k_system,
             std::format("sent player {} the {} sticker designs bought this session", id, m_sync.session().size()));
}

std::string DecalDesignShare::dump() const
{
    if (m_sync.session().empty())
    {
        return {};
    }
    return std::format("sticker designs: {} bought this session, {} added here", m_sync.session().size(), m_added);
}

} // namespace gsscoop::game
