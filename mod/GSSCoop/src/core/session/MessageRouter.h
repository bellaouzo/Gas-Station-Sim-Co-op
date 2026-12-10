#pragma once
// Hands each shared-state message to the handlers registered for its type, if it came the way that type goes.
#include "Session.h"

#include <array>
#include <cstddef>
#include <functional>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace gsscoop::core
{

enum class Direction
{
    None,     // the session's own; never routed
    ToHost,   // sent by a client; only the host takes it
    ToClient, // sent by the host; only a client takes it
    Both,
};

template <class M, class... Ts> inline constexpr bool is_one_of = (std::is_same_v<M, Ts> || ...);

template <class M> constexpr Direction direction_of()
{
    if constexpr (is_one_of<M, NozzlePoseMsg, ItemTransformsMsg, ItemGoneMsg, PalletCarryMsg, ToolCarryMsg,
                            CheckoutEventMsg, CheckoutItemsMsg, FuelProgressMsg, CarWashStrokesMsg>)
    {
        return Direction::Both;
    }
    else if constexpr (is_one_of<M, MoneyDeltaMsg, ShelfDeltaMsg, WarehouseDeltaMsg, LockClaimMsg, LockReleaseMsg,
                                 CheckoutResultMsg, ActionRequestMsg, ItemAnnounceMsg, ItemUpdateMsg, TruckDoorMsg,
                                 PalletDoneMsg, DeliveryOrderMsg, TankDeltaMsg, FuelOrderMsg, QuestReportMsg,
                                 LitterAnnounceMsg, BinFillMsg, RegisterWornMsg, WallPaintedMsg, MailOpenedMsg,
                                 StationChangesMsg, StatAddedMsg, CarWashUsedMsg, CarWashProgressMsg, ResyncRequestMsg>)
    {
        return Direction::ToHost;
    }
    else if constexpr (is_one_of<M, EntityBindMsg, EntityGoneMsg, MoneyStateMsg, TimeSyncMsg, ShelfContentsMsg,
                                 ShelfStockMsg, LockStateMsg, WarehouseContentsMsg, WarehouseStockMsg, ActionResultMsg,
                                 ActionAppliedMsg, CustomerSpawnMsg, CustomerGoneMsg, AiTransformsMsg, CustomerAnimMsg,
                                 CustomerMontageMsg, CustomerTaskMsg, CheckoutBasketMsg, FieldValuesMsg,
                                 ForwardedCallMsg, ItemSpawnMsg, ItemStateMsg, BuildingLevelMsg, MapUnlockedMsg,
                                 LevelStateMsg, DeliveryTruckMsg, TankLevelMsg, DeliveryComingMsg, TankerHoseMsg,
                                 WorldTogglesMsg, QuestStateMsg, LitterSpawnMsg, LitterGoneMsg, LitterSyncedMsg,
                                 GameEventsMsg, RuinStateMsg, TrunkLootMsg, BinStateMsg, RegisterWearMsg, WallPaintMsg,
                                 PieceSpawnMsg, PieceMoveMsg, PieceGoneMsg, PiecesSyncedMsg, MailReadMsg,
                                 StationTotalsMsg, CarWashStateMsg, CarWashCarMsg, UnlockTagsMsg, WorkerSpawnMsg,
                                 WorkerGoneMsg, WorkerEnergyMsg, WorkerRosterMsg, StateDigestMsg, VehicleStateMsg,
                                 CustomerMoodMsg, LotteryScreenMsg>)

    {
        return Direction::ToClient;
    }
    else
    {
        return Direction::None;
    }
}

inline Direction direction_of(const Message& msg)
{
    return std::visit([](const auto& m) { return direction_of<std::decay_t<decltype(m)>>(); }, msg);
}

constexpr bool accepts(Direction dir, Role local)
{
    switch (dir)
    {
    case Direction::Both:
        return true;
    case Direction::ToHost:
        return local == Role::Host;
    case Direction::ToClient:
        return local == Role::Client;
    default:
        return false;
    }
}

template <class T, class... Ts> constexpr std::size_t index_in(const std::variant<Ts...>*)
{
    constexpr bool same[] = {std::is_same_v<T, Ts>...};
    for (std::size_t i = 0; i < sizeof...(Ts); ++i)
    {
        if (same[i])
        {
            return i;
        }
    }
    return sizeof...(Ts);
}

template <class T> constexpr std::size_t message_index = index_in<T>(static_cast<const Message*>(nullptr));

template <class Context> class MessageRouter
{
  public:
    // Handlers for one type run in the order they were added; first puts this one ahead of the rest.
    template <class M, class Fn> void on(Fn&& fn, bool first = false)
    {
        static_assert(message_index<M> < std::variant_size_v<MessageVariant>, "not a Message type");
        static_assert(direction_of<M>() != Direction::None, "the session handles this message itself");
        Route route{direction_of<M>(), [fn = std::forward<Fn>(fn)](Context& ctx, PlayerId from, const Message& msg) {
                        fn(ctx, from, std::get<M>(msg));
                    }};
        auto& routes = m_routes[message_index<M>];
        routes.insert(first ? routes.begin() : routes.end(), std::move(route));
    }

    // false if nothing here takes this message coming this way
    bool route(Context& ctx, Role local, PlayerId from, const Message& msg) const
    {
        bool taken = false;
        for (const auto& route : m_routes[msg.index()])
        {
            if (accepts(route.dir, local))
            {
                route.fn(ctx, from, msg);
                taken = true;
            }
        }
        return taken;
    }

  private:
    struct Route
    {
        Direction dir;
        std::function<void(Context&, PlayerId, const Message&)> fn;
    };

    std::array<std::vector<Route>, std::variant_size_v<MessageVariant>> m_routes;
};

} // namespace gsscoop::core
