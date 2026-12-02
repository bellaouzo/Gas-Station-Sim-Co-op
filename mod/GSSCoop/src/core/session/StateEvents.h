#pragma once
// The events for shared-state messages, which the session passes on without looking inside.
#include "Session.h"

#include <optional>

namespace gsscoop::core
{

// a client's message to the host, tagged with the sender; nullopt if it isn't one a client may send
std::optional<SessionEvent> event_from_client(PlayerId from, const Message& msg);

// the host's message to a client in the session; nullopt if it isn't shared state
std::optional<SessionEvent> event_from_host(const Message& msg);

} // namespace gsscoop::core
