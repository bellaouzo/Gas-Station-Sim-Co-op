#pragma once
// Requests the host decides and its answers; part of the Message variant.
#include "core/Types.h"
#include "MsgType.h"

#include <cstdint>
#include <tuple>

namespace gsscoop::core
{

// A player action the host decides (docs/protocol.md, "Actions"). Each action encodes its own args
// and reply data with ByteWriter.
using ActionId = std::uint16_t;
using RequestId = std::uint32_t;

enum class ActionStatus : std::uint8_t
{
    Accepted = 0,
    Denied = 1,        // the host's game said no (busy, out of stock, ...)
    UnknownAction = 2, // the host has no handler for it
    BadArgs = 3,
    TimedOut = 255, // local only: no answer arrived; never sent
};

struct ActionRequestMsg
{
    static constexpr MsgType k_type = MsgType::ActionRequest;
    static constexpr Direction k_dir = Direction::ToHost;
    RequestId request{}; // never 0, chosen by the client
    ActionId action{};   // never 0
    NetId entity{k_no_entity};
    Bytes args;

    static constexpr auto k_fields = std::tuple{&ActionRequestMsg::request, &ActionRequestMsg::action,
                                                &ActionRequestMsg::entity, &ActionRequestMsg::args};
    bool valid() const { return request != 0 && action != 0; }
};

// Sent back to the requester only.
struct ActionResultMsg
{
    static constexpr MsgType k_type = MsgType::ActionResult;
    static constexpr Direction k_dir = Direction::ToClient;
    RequestId request{};
    ActionStatus status{ActionStatus::Accepted};
    Bytes data;

    static constexpr auto k_fields =
        std::tuple{&ActionResultMsg::request, &ActionResultMsg::status, &ActionResultMsg::data};
    bool valid() const { return request != 0 && status <= ActionStatus::BadArgs; }
};

// Sent to every client after an accepted action that changed shared state.
struct ActionAppliedMsg
{
    static constexpr MsgType k_type = MsgType::ActionApplied;
    static constexpr Direction k_dir = Direction::ToClient;
    ActionId action{};
    NetId entity{k_no_entity};
    PlayerId by{k_no_player};
    Bytes data;

    static constexpr auto k_fields = std::tuple{&ActionAppliedMsg::action, &ActionAppliedMsg::entity,
                                                &ActionAppliedMsg::by, &ActionAppliedMsg::data};
    bool valid() const { return action != 0; }
};

} // namespace gsscoop::core
