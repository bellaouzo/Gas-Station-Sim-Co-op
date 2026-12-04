#include "StateEvents.h"

#include <variant>

namespace gsscoop::core
{
namespace
{

using MaybeEvent = std::optional<SessionEvent>;

template <class... Ts> struct Overloaded : Ts...
{
    using Ts::operator()...;
};

} // namespace

std::optional<SessionEvent> event_from_client(PlayerId from, const Message& msg)
{
    return std::visit(
        Overloaded{
            [&](const MoneyDeltaMsg& m) -> MaybeEvent { return ev::MoneyDelta{from, m.delta}; },
            [&](const ShelfDeltaMsg& m) -> MaybeEvent { return ev::ShelfDelta{from, m}; },
            [&](const WarehouseDeltaMsg& m) -> MaybeEvent { return ev::WarehouseDelta{from, m}; },
            [&](const LockClaimMsg& m) -> MaybeEvent { return ev::LockClaim{from, m.station}; },
            [&](const LockReleaseMsg& m) -> MaybeEvent { return ev::LockRelease{from, m.station}; },
            [&](const NozzlePoseMsg& m) -> MaybeEvent { return ev::NozzlePose{from, m}; },
            [&](const CheckoutResultMsg& m) -> MaybeEvent { return ev::CheckoutResult{from, m}; },
            [&](const ActionRequestMsg& m) -> MaybeEvent { return ev::ActionRequest{from, m}; },
            [&](const ItemAnnounceMsg& m) -> MaybeEvent { return ev::ItemAnnounce{from, m}; },
            [&](const ItemUpdateMsg& m) -> MaybeEvent { return ev::ItemUpdate{from, m}; },
            [&](const ItemTransformsMsg& m) -> MaybeEvent { return ev::ItemTransforms{from, m}; },
            [&](const ItemGoneMsg& m) -> MaybeEvent { return ev::ItemGone{from, m.id}; },
            [](const auto&) -> MaybeEvent { return std::nullopt; },
        },
        msg);
}

std::optional<SessionEvent> event_from_host(const Message& msg)
{
    return std::visit(
        Overloaded{
            [](const EntityBindMsg& m) -> MaybeEvent { return ev::EntityBound{m}; },
            [](const EntityGoneMsg& m) -> MaybeEvent { return ev::EntityGone{m.id}; },
            [](const MoneyStateMsg& m) -> MaybeEvent { return ev::MoneyState{m.balance}; },
            [](const TimeSyncMsg& m) -> MaybeEvent { return ev::TimeSync{m}; },
            [](const ShelfContentsMsg& m) -> MaybeEvent { return ev::ShelfContents{m}; },
            [](const ShelfStockMsg& m) -> MaybeEvent { return ev::ShelfStock{m}; },
            [](const LockStateMsg& m) -> MaybeEvent { return ev::LockState{m}; },
            [](const NozzlePoseMsg& m) -> MaybeEvent { return ev::NozzlePose{m.sender, m}; },
            [](const WarehouseContentsMsg& m) -> MaybeEvent { return ev::WarehouseContents{m}; },
            [](const WarehouseStockMsg& m) -> MaybeEvent { return ev::WarehouseStock{m}; },
            [](const ActionResultMsg& m) -> MaybeEvent { return ev::ActionResult{m}; },
            [](const ActionAppliedMsg& m) -> MaybeEvent { return ev::ActionApplied{m}; },
            [](const CustomerSpawnMsg& m) -> MaybeEvent { return ev::CustomerSpawn{m}; },
            [](const CustomerGoneMsg& m) -> MaybeEvent { return ev::CustomerGone{m.id}; },
            [](const AiTransformsMsg& m) -> MaybeEvent { return ev::AiTransforms{m}; },
            [](const CustomerAnimMsg& m) -> MaybeEvent { return ev::CustomerAnim{m}; },
            [](const CustomerMontageMsg& m) -> MaybeEvent { return ev::CustomerMontage{m}; },
            [](const CustomerTaskMsg& m) -> MaybeEvent { return ev::CustomerTask{m}; },
            [](const CheckoutBasketMsg& m) -> MaybeEvent { return ev::CheckoutBasket{m}; },
            [](const FieldValuesMsg& m) -> MaybeEvent { return ev::FieldValues{m}; },
            [](const ForwardedCallMsg& m) -> MaybeEvent { return ev::ForwardedCall{m}; },
            [](const ItemSpawnMsg& m) -> MaybeEvent { return ev::ItemSpawn{m}; },
            [](const ItemStateMsg& m) -> MaybeEvent { return ev::ItemState{m}; },
            [](const ItemTransformsMsg& m) -> MaybeEvent { return ev::ItemTransforms{m.sender, m}; },
            [](const ItemGoneMsg& m) -> MaybeEvent { return ev::ItemGone{k_host_player, m.id}; },
            [](const BuildingLevelMsg& m) -> MaybeEvent { return ev::BuildingLevel{m}; },
            [](const MapUnlockedMsg& m) -> MaybeEvent { return ev::MapUnlocked{m}; },
            [](const LevelStateMsg& m) -> MaybeEvent { return ev::LevelState{m}; },
            [](const auto&) -> MaybeEvent { return std::nullopt; },
        },
        msg);
}

} // namespace gsscoop::core
