#pragma once
// Random world events the host rolls: running GSSEvents and sandstorm ruins
// (docs/systems/events.md); part of the Message variant.
#include "core/Types.h"
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

// FTimeStruct as the game keeps it.
struct EventClock
{
    std::int32_t days{};
    std::int32_t hours{};
    std::int32_t minutes{};
    float time_of_day{};

    static constexpr auto k_fields =
        std::tuple{&EventClock::days, &EventClock::hours, &EventClock::minutes, &EventClock::time_of_day};
    bool valid() const { return days >= 0 && hours >= 0 && minutes >= 0 && std::isfinite(time_of_day); }
    bool operator==(const EventClock&) const = default;
};

// One GSSEvent running on the host, with its FGSSEventTime.
struct RunningEvent
{
    std::string event_class; // full class path
    EventClock current;
    EventClock max;

    static constexpr auto k_fields = std::tuple{&RunningEvent::event_class, &RunningEvent::current, &RunningEvent::max};
    bool valid() const { return !event_class.empty(); }
};

// Every mirrored event running on the host. Sent when the list changes and to joiners.
struct GameEventsMsg
{
    static constexpr MsgType k_type = MsgType::GameEvents;
    static constexpr Direction k_dir = Direction::ToClient;
    std::vector<RunningEvent> running;

    static constexpr auto k_fields = std::tuple{&GameEventsMsg::running};
};

// The ruin spawners (entity ids) that hold a ruin on the host. Sent on every change and to joiners.
struct RuinStateMsg
{
    static constexpr MsgType k_type = MsgType::RuinState;
    static constexpr Direction k_dir = Direction::ToClient;
    std::vector<NetId> with_ruin;

    static constexpr auto k_fields = std::tuple{&RuinStateMsg::with_ruin};
    bool valid() const
    {
        for (NetId id : with_ruin)
        {
            if (id == k_no_entity)
            {
                return false;
            }
        }
        return true;
    }
};

} // namespace gsscoop::core
