// The part of PlacementShare that handles messages and actions from other players.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/PlacementMessages.h"
#include "core/Rotation.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "PlacementShare.h"

#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "placing";

std::string where(const core::Vec3& v)
{
    return std::format("({:.0f}, {:.0f}, {:.0f})", v.x, v.y, v.z);
}

core::ActionReply denied()
{
    return core::ActionReply{core::ActionStatus::Denied, {}, {}};
}

} // namespace

void PlacementShare::routes(SyncRouter& router)
{
    router.on<core::PieceSpawnMsg>([this](SyncContext&, core::PlayerId, const core::PieceSpawnMsg& m) { on_spawn(m); });
    router.on<core::PieceMoveMsg>([this](SyncContext&, core::PlayerId, const core::PieceMoveMsg& m) { on_moved(m); });
    router.on<core::PieceGoneMsg>([this](SyncContext&, core::PlayerId, const core::PieceGoneMsg& m) { on_gone(m.id); });
    router.on<core::PiecesSyncedMsg>(
        [this](SyncContext&, core::PlayerId, const core::PiecesSyncedMsg& m) { on_synced(m); });
}

void PlacementShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    std::uint32_t sent = 0;
    for (const core::NetId piece : m_table.ids())
    {
        if (const core::PieceRecord* r = m_table.find(piece))
        {
            ctx.out.to_player(id, core::piece_spawn_msg(piece, *r, 0));
            ++sent;
        }
    }
    ctx.out.to_player(id, core::PiecesSyncedMsg{sent});
    log_info(k_system, std::format("sent player {} {} shelves and decorations", id, sent));
}

core::ActionReply PlacementShare::on_place(core::PlayerId from, std::span<const std::uint8_t> data)
{
    const auto args = m_running ? core::decode_place(data) : std::nullopt;
    if (!args || !m_entities)
    {
        return core::ActionReply{core::ActionStatus::BadArgs, {}, {}};
    }
    const core::PieceRecord record{args->piece_class, args->pos, args->rot, false};
    const std::string name = short_class_name(record.piece_class);
    // The same request again after its answer was lost: the first one is already standing there.
    for (const core::NetId id : m_table.ids())
    {
        const core::PieceRecord* r = m_table.find(id);
        if (r && r->piece_class == record.piece_class && distance_cm(r->pos, record.pos) <= k_repeat_cm)
        {
            m_outgoing.push(core::piece_spawn_msg(id, *r, args->token));
            log_info(k_system,
                     std::format("player {} asked again to place {} {}; answered with the same one", from, name, id));
            return core::ActionReply{};
        }
    }
    if (!m_actors.placeable_class(record.piece_class))
    {
        log_warn(k_system, std::format("player {} asked to place {}, which is not a shelf or decoration", from,
                                       record.piece_class));
        return denied();
    }
    UObject* actor = m_actors.spawn(world(), record);
    const core::NetId id = actor ? m_entities->add(actor) : core::k_no_entity;
    if (id == core::k_no_entity)
    {
        log_warn(k_system, std::format("player {}'s {} could not be spawned here; not placed", from, name));
        if (actor)
        {
            m_actors.destroy(handle_of(actor));
        }
        return denied();
    }
    m_table.put(id, record);
    m_table.bind(id, handle_of(actor), true);
    apply_pose(id, handle_of(actor), record.pos, record.rot);
    traffic(actor, true);
    m_outgoing.push(core::piece_spawn_msg(id, record, args->token));
    ++m_placed;
    log_info(k_system, std::format("player {} placed {} {} at {} ({}); placed here too", from, name, id,
                                   where(record.pos), core::turn_text(record.rot)));
    return core::ActionReply{};
}

core::ActionReply PlacementShare::on_move(core::PlayerId from, core::NetId id, std::span<const std::uint8_t> data)
{
    const auto args = m_running ? core::decode_move(data) : std::nullopt;
    if (!args)
    {
        return core::ActionReply{core::ActionStatus::BadArgs, {}, {}};
    }
    const core::PieceRecord* r = m_table.find(id);
    const auto handle = m_table.handle_of(id);
    if (!r || !handle || !m_actors.actor(*handle))
    {
        log_info(k_system, std::format("player {} moved piece {}, which isn't here", from, id));
        return denied();
    }
    const std::string name = short_class_name(r->piece_class);
    m_table.set_pose(id, args->pos, args->rot);
    apply_pose(id, *handle, args->pos, args->rot);
    if (m_entities)
    {
        m_entities->set_pos(id, args->pos);
    }
    m_outgoing.push(core::PieceMoveMsg{id, args->pos, args->rot});
    ++m_moved;
    log_info(k_system, std::format("player {} moved {} {} to {} ({}); moved here too", from, name, id, where(args->pos),
                                   core::turn_text(args->rot)));
    return core::ActionReply{};
}

core::ActionReply PlacementShare::on_remove(core::PlayerId from, core::NetId id)
{
    const core::PieceRecord* r = m_running ? m_table.find(id) : nullptr;
    if (!r || !m_table.removable(id))
    {
        log_info(k_system, std::format("player {} removed piece {}, which isn't here or came with a level", from, id));
        return denied();
    }
    const std::string name = short_class_name(r->piece_class);
    if (const auto handle = m_table.handle_of(id))
    {
        if (UObject* actor = m_actors.actor(*handle))
        {
            traffic(actor, false);
        }
        m_actors.destroy(*handle);
    }
    m_table.remove(id);
    m_outgoing.push(core::PieceGoneMsg{id});
    ++m_removed;
    log_info(k_system, std::format("player {} stored or removed {} {}; removed here too", from, name, id));
    return core::ActionReply{};
}

void PlacementShare::on_spawn(const core::PieceSpawnMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const core::PieceRecord record = core::record_of(msg);
    const auto bound = m_table.handle_of(msg.id);
    m_table.put(msg.id, record);
    if (msg.token != 0)
    {
        if (const auto handle = m_table.take_token(msg.token); handle && m_actors.actor(*handle))
        {
            bind_piece(msg.id, *handle, true);
            log_info(k_system,
                     std::format("the host placed this game's {} as {}", short_class_name(msg.piece_class), msg.id));
            return;
        }
    }
    if (bound && m_actors.actor(*bound))
    {
        apply_pose(msg.id, *bound, record.pos, record.rot);
        return;
    }
    m_scan.reset(); // paired or spawned on the next scan
}

void PlacementShare::on_moved(const core::PieceMoveMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    if (!m_table.find(msg.id))
    {
        // Named on the host after this client joined, and it came with a level here too.
        UObject* actor = m_entities ? m_entities->actor(msg.id) : nullptr;
        if (!actor || !is_piece(actor))
        {
            return;
        }
        m_actors.remember(actor);
        const core::PieceSeen s = m_actors.describe(actor, world(), m_pawn.Get());
        m_table.put(msg.id, s.record);
        bind_piece(msg.id, s.handle, core::removable(s));
    }
    m_table.set_pose(msg.id, msg.pos, msg.rot);
    const auto handle = m_table.handle_of(msg.id);
    UObject* actor = handle ? m_actors.actor(*handle) : nullptr;
    // One this player is holding stays in hand; where it is put down goes to the host.
    if (actor && m_actors.describe(actor, world(), m_pawn.Get()).settled)
    {
        apply_pose(msg.id, *handle, msg.pos, msg.rot);
        log_info(k_system, std::format("{} {} moved to {} ({}) like the host's",
                                       short_class_name(m_table.find(msg.id)->piece_class), msg.id, where(msg.pos),
                                       core::turn_text(msg.rot)));
    }
}

void PlacementShare::on_gone(core::NetId id)
{
    if (!m_running || !m_table.find(id))
    {
        return;
    }
    const std::string name = short_class_name(m_table.find(id)->piece_class);
    if (const auto handle = m_table.handle_of(id))
    {
        m_actors.destroy(*handle);
    }
    m_table.remove(id);
    log_info(k_system, std::format("the host removed {} {}", name, id));
}

void PlacementShare::on_synced(const core::PiecesSyncedMsg& msg)
{
    if (!m_running || m_synced)
    {
        return;
    }
    m_synced = true;
    m_settle_due = true;
    m_scan.reset();
    log_info(k_system,
             std::format("the host has {} shelves and decorations; pairing them on the next scan", msg.count));
}

void PlacementShare::apply_pose(core::NetId id, core::EntityHandle handle, const core::Vec3& pos, const core::Rot3& rot)
{
    const auto after = m_actors.place(handle, pos, rot);
    if (!after)
    {
        return;
    }
    m_table.applied(id, after->pos, after->rot);
    if (!core::same_pose(core::PieceRecord{after->piece_class, pos, rot, false}, *after))
    {
        log_warn(k_system, std::format("{} {} stays at {} ({}) instead of {} ({}); it won't be sent back",
                                       short_class_name(after->piece_class), id, where(after->pos),
                                       core::turn_text(after->rot), where(pos), core::turn_text(rot)));
    }
}

void PlacementShare::traffic(UObject* piece, bool placed)
{
    UObject* manager = is_decoration(piece) ? m_singletons.find(L"TrafficManagerSubsystem", m_now) : nullptr;
    if (!manager)
    {
        return;
    }
    FunctionCall call(manager, placed ? STR("OnMovableDecorationPlaced") : STR("OnMovableDecorationRemoved"));
    if (!call.set<UObject*>(placed ? "DecorationPlaced" : "DecorationRemoved", piece) || !call.invoke())
    {
        log_warn(k_system, "can't tell the traffic manager about a decoration a player placed or removed");
    }
}

} // namespace gsscoop::game
