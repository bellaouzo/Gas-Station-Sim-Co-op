#include "BinShare.h"

#include "game/engine/EntityRegistry.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"
#include "TrashBins.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "bins";
constexpr std::size_t k_log_each = 3;
constexpr double k_id_grace = 6.0;
constexpr const char* k_use_item = "/Script/GSS2.Item:UseItem";
constexpr const char* k_fill = "/Script/GSS2.TrashBin:UpdateTrashBinCapacity";
constexpr const char* k_empty = "/Script/GSS2.TrashBin:EmptyTrash";
constexpr const char* k_bag_click =
    "/Game/Blueprints/KeyItems/BigTrashBag_BP.BigTrashBag_BP_C:InpActEvt_LPM_K2Node_InputActionEvent_0";
constexpr const char* k_bin_overlap =
    "/Game/Blueprints/Buildings/A_Decoration/TrashBin_Base_BP.TrashBin_Base_BP_C:OnOnverlapedActor";
constexpr const char* k_bin_box =
    "/Game/Blueprints/Buildings/A_Decoration/TrashBin_Base_BP.TrashBin_Base_BP_C:"
    "BndEvt__Box_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature";
constexpr const char* k_vacuum_clean =
    "/Game/DLC001_Customization/Blueprints/Tools/Vacuum/BP_VacuumProjectileBase.BP_VacuumProjectileBase_C:"
    "CleanTrashBin";
constexpr const char* k_empty_click =
    "/Game/Blueprints/Buildings/A_Decoration/TrashBinSmall_BP.TrashBinSmall_BP_C:SimpleInteraction";
constexpr const char* k_redraws[] = {
    "/Game/Blueprints/Buildings/A_Decoration/TrashBinSmall_BP.TrashBinSmall_BP_C:OnTrashBinCapacityUpdated",
    "/Game/Blueprints/Items/Container_BP.Container_BP_C:OnTrashBinCapacityUpdated",
};

} // namespace

void BinShare::install(HookRegistry& hooks)
{
    hooks.on(
        k_use_item, k_system,
        [this](HookCall& call) {
            UObject* pawn = call.get<UObject*>("Pawn").value_or(nullptr);
            if (m_running && (!m_pawn.Get() || pawn == m_pawn.Get()))
            {
                m_using.enter(HookRegistry::frame());
            }
        },
        [this](HookCall& call) {
            UObject* pawn = call.get<UObject*>("Pawn").value_or(nullptr);
            if ((!m_pawn.Get() || pawn == m_pawn.Get()) && m_using.leave(HookRegistry::frame()))
            {
                m_released[call.self()] = m_now;
            }
        });
    hooks.post(k_fill, k_system, [this](HookCall& call) { on_fill(call); });
    hooks.block(k_bin_overlap, k_system, [this](HookCall& call) {
        return blocks_overlap(call.self(), call.get<UObject*>("Actor").value_or(nullptr));
    });
    hooks.block(k_bin_box, k_system, [this](HookCall& call) {
        return blocks_overlap(call.self(), call.get<UObject*>("OtherActor").value_or(nullptr));
    });
    for (const char* path : {k_bin_overlap, k_bin_box})
    {
        hooks.post(path, k_system, [this](HookCall&) { m_landing = 0; });
    }
    for (const char* path : k_redraws)
    {
        hooks.post(path, k_system, [this](HookCall&) { m_redrawn = m_redrawn || m_applying; });
    }
    hooks.block(k_empty_click, k_system, [this](HookCall& call) { return on_empty_click(call); });
    hooks.on(
        k_bag_click, k_system, [this](HookCall&) { m_bagging.enter(HookRegistry::frame()); },
        [this](HookCall&) { m_bagging.leave(HookRegistry::frame()); });
    hooks.on(
        k_vacuum_clean, k_system, [this](HookCall&) { m_vacuuming.enter(HookRegistry::frame()); },
        [this](HookCall&) { m_vacuuming.leave(HookRegistry::frame()); });
    hooks.on(
        k_empty, k_system, [this](HookCall& call) { m_empty_before = bin_level(call.self()).capacity; },
        [this](HookCall& call) { on_local_empty(call.self()); });
    m_actions.handle(core::k_action_bin_empty,
                     [this](core::PlayerId from, core::NetId bin, auto) { return on_empty(from, bin); });
}

void BinShare::routes(SyncRouter& router)
{
    router.on<core::BinStateMsg>([this](SyncContext&, core::PlayerId, const core::BinStateMsg& m) { on_state(m); });
    router.on<core::BinFillMsg>(
        [this](SyncContext&, core::PlayerId from, const core::BinFillMsg& m) { on_remote_fill(from, m); });
}

void BinShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_entities = &ctx.entities;
    m_running = check_bin_layout(k_system);
}

void BinShare::stop()
{
    m_running = false;
    m_sync.clear();
    m_entities = nullptr;
    m_pawn = FWeakObjectPtr();
    m_poll.reset();
    m_using.reset();
    m_landing = 0;
    m_released.clear();
    m_redrawn = false;
    m_applying = false;
    m_passing = false;
    m_bagging.reset();
    m_vacuuming.reset();
    m_empty_before = 0.f;
    m_fills.clear();
    m_ask.reset();
    m_blocked = 0;
    m_reported = 0;
    m_fixed = 0;
    m_emptied = 0;
    m_named = static_cast<std::size_t>(-1);
    m_warned_unnamed = false;
    m_unnamed_since.reset();
}

void BinShare::update(UWorld*, UObject* pawn, double now)
{
    if (!m_running)
    {
        return;
    }
    m_pawn = FWeakObjectPtr(pawn);
    m_now = now;
    m_landing = 0;
    std::erase_if(m_released, [now](const auto& r) { return now - r.second > k_landing_window; });
}

core::NetId BinShare::bin_id(UObject* bin) const
{
    return m_entities && bin ? m_entities->id_of(bin) : core::k_no_entity;
}

std::map<core::NetId, core::BinLevel> BinShare::levels() const
{
    std::map<core::NetId, core::BinLevel> out;
    if (!m_entities)
    {
        return out;
    }
    for (const core::NetId id : m_entities->ids_of_class(L"TrashBin"))
    {
        if (UObject* actor = m_entities->actor(id); is_bin(actor))
        {
            out.emplace(id, bin_level(actor));
        }
    }
    return out;
}

void BinShare::tick(SyncContext& ctx)
{
    if (!m_running || ctx.session.local_id() == core::k_no_player)
    {
        return;
    }
    m_now = ctx.now;
    if (host())
    {
        host_tick(ctx);
    }
    else
    {
        client_tick(ctx);
    }
}

void BinShare::host_tick(SyncContext& ctx)
{
    if (m_poll.waiting(ctx.now))
    {
        return;
    }
    m_poll.wait(ctx.now);
    const auto all = levels();
    note_count(all.size());
    const auto changed = m_sync.changed(all);
    for (const auto& [bin, level] : changed)
    {
        ctx.out.broadcast(core::BinStateMsg{bin, level.capacity, level.full});
        if (changed.size() <= k_log_each)
        {
            log_info(k_system, std::format("bin {} is at {}; sent to everyone", bin, bin_level_text(level)));
        }
    }
    if (changed.size() > k_log_each)
    {
        log_info(k_system, std::format("{} trash bins read", changed.size()));
    }
}

// Bins get their ids from EntityRegistry's scan every 2 s, which also finds bins in sublevels that stream in
// later, so the count is logged whenever it changes, and once when the world's bins still have no ids a few
// scans after they were first seen.
void BinShare::note_count(std::size_t named)
{
    if (named != m_named)
    {
        m_named = named;
        log_info(k_system, std::format("{} trash bins have ids", named));
    }
    if (named > 0)
    {
        m_unnamed_since.reset();
        return;
    }
    if (m_warned_unnamed)
    {
        return;
    }
    const std::size_t here = count_bins();
    if (here == 0)
    {
        return;
    }
    if (!m_unnamed_since)
    {
        m_unnamed_since = m_now;
    }
    else if (m_now - *m_unnamed_since >= k_id_grace)
    {
        m_warned_unnamed = true;
        log_warn(k_system,
                 std::format("{} trash bins are in this world but none has an id after {:.0f} s", here, k_id_grace));
    }
}

void BinShare::client_tick(SyncContext& ctx)
{
    for (const auto& fill : m_fills)
    {
        ctx.out.to_host(fill);
    }
    m_fills.clear();
    if (m_ask && !m_ask->sent)
    {
        m_ask->sent = true;
        m_actions.request(ctx, core::k_action_bin_empty, m_ask->bin, {},
                          [this](const core::ActionOutcome& outcome) { on_empty_answer(outcome); });
    }
    if (m_poll.waiting(ctx.now))
    {
        return;
    }
    m_poll.wait(ctx.now);
    const auto all = levels();
    note_count(all.size());
    for (const auto& [bin, level] : all)
    {
        if (const auto fix = m_sync.drift(bin, level, ctx.now, k_drift_grace))
        {
            ++m_fixed;
            log_info(k_system, std::format("bin {} was at {} here; putting it back to the host's {}", bin,
                                           bin_level_text(level), bin_level_text(*fix)));
            apply_level(m_entities->actor(bin), bin, *fix, "put back");
        }
    }
}

void BinShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    const auto all = levels();
    for (const auto& [bin, level] : all)
    {
        ctx.out.to_player(id, core::BinStateMsg{bin, level.capacity, level.full});
    }
    log_info(k_system, std::format("sent player {} the fill of {} trash bins", id, all.size()));
}

std::string BinShare::dump() const
{
    if (!m_running)
    {
        return {};
    }
    return std::format("bins: {} throws reported, {} bins put back, {} emptied, {} bin overlaps skipped", m_reported,
                       m_fixed, m_emptied, m_blocked);
}

} // namespace gsscoop::game
