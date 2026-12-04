#include "SyncSystems.h"

// SyncSystems: the session events that only hand a message to one system.

namespace gsscoop::game
{

bool SyncSystems::on(core::Session&, const core::ev::RemoteTransform& e, double now)
{
    if (m_config.sync_players)
    {
        m_puppets.push(e.transform, now);
    }
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::EntityBound& e, double)
{
    m_entities.on_bind(e.bind);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::EntityGone& e, double)
{
    m_entities.on_gone(e.id);
    return true;
}

bool SyncSystems::on(core::Session& session, const core::ev::MoneyDelta& e, double now)
{
    m_money.on_delta(session, e.from, e.delta, now);
    return true;
}

bool SyncSystems::on(core::Session& session, const core::ev::MoneyState& e, double now)
{
    m_money.on_state(session, e.balance, now);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::TimeSync& e, double now)
{
    m_clock.on_sync(e.time, now);
    return true;
}

bool SyncSystems::on(core::Session& session, const core::ev::ShelfDelta& e, double)
{
    m_shelves.on_delta(session, m_entities, e.from, e.delta);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::ShelfContents& e, double)
{
    m_shelves.on_contents(e.contents);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::ShelfStock& e, double)
{
    m_shelves.on_stock(e.stock);
    return true;
}

bool SyncSystems::on(core::Session& session, const core::ev::WarehouseDelta& e, double now)
{
    m_warehouse.on_delta(session, e.from, e.delta, now);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::WarehouseContents& e, double)
{
    m_warehouse.on_contents(e.contents);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::WarehouseStock& e, double)
{
    m_warehouse.on_stock(e.stock);
    return true;
}

bool SyncSystems::on(core::Session& session, const core::ev::LockClaim& e, double)
{
    m_locks.on_claim(session, e.from, e.station);
    return true;
}

bool SyncSystems::on(core::Session& session, const core::ev::LockRelease& e, double)
{
    m_locks.on_release(session, e.from, e.station);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::LockState& e, double)
{
    m_locks.on_state(e.state);
    return true;
}

bool SyncSystems::on(core::Session& session, const core::ev::NozzlePose& e, double now)
{
    m_nozzles.on_pose(session, e.from, e.pose, now);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::CustomerSpawn& e, double)
{
    m_customers.on_spawn(e.spawn);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::CustomerGone& e, double)
{
    m_checkout.on_customer_gone(e.id);
    m_customers.on_gone(e.id);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::AiTransforms& e, double now)
{
    m_customers.on_transforms(e.transforms, now);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::CustomerAnim& e, double)
{
    m_customers.on_anim(e.anim);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::CustomerMontage& e, double)
{
    m_customers.on_montage(e.montage);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::CustomerTask& e, double)
{
    m_customers.on_task(e.task);
    m_checkout.on_task(e.task);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::CheckoutBasket& e, double)
{
    m_checkout.on_basket(e.basket);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::CheckoutResult& e, double)
{
    m_checkout.on_result(e.from, e.result);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::FieldValues& e, double now)
{
    m_field_mirror.on_values(m_entities, e.values, now);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::ForwardedCall& e, double now)
{
    m_call_forward.on_call(m_entities, e.call, now);
    return true;
}

bool SyncSystems::on(core::Session& session, const core::ev::ActionRequest& e, double)
{
    auto out = m_action_host.handle(e.from, e.request);
    session.send_to_player(e.from, out.result);
    if (out.applied)
    {
        session.broadcast(*out.applied);
    }
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::ActionResult& e, double)
{
    m_action_client.on_result(e.result);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::ActionApplied& e, double)
{
    m_action_client.on_applied(e.applied);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::ItemSpawn& e, double)
{
    m_items.on_spawn(e.spawn);
    return true;
}

bool SyncSystems::on(core::Session& session, const core::ev::ItemAnnounce& e, double)
{
    m_items.on_announce(session, e.from, e.announce);
    return true;
}

bool SyncSystems::on(core::Session& session, const core::ev::ItemUpdate& e, double)
{
    m_items.on_update(session, e.from, e.update);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::ItemState& e, double)
{
    m_items.on_state(e.state);
    return true;
}

bool SyncSystems::on(core::Session& session, const core::ev::ItemTransforms& e, double now)
{
    m_items.on_transforms(session, e.from, e.transforms, now);
    return true;
}

bool SyncSystems::on(core::Session& session, const core::ev::ItemGone& e, double)
{
    m_items.on_gone(session, e.from, e.id);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::BuildingLevel& e, double now)
{
    m_building.on_level(e.level, now);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::MapUnlocked& e, double now)
{
    m_building.on_map(e.map, now);
    return true;
}

bool SyncSystems::on(core::Session&, const core::ev::LevelState& e, double now)
{
    m_building.on_level_state(e.state, now);
    return true;
}

} // namespace gsscoop::game
