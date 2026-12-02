#pragma once
#include "Session.h"

#include <utility>
#include <vector>

namespace gsscoop::core
{

// Feeds transport events to the session one at a time and applies what each produced before the next
// is handled. Batching them would let a broadcast caused by an earlier event reach a client whose Hello
// was handled later, before its join snapshot. apply returns false once it has ended the session; the
// session may be gone by then, so nothing touches it after that.
template <class Apply> bool pump_session(Session& session, std::vector<TransportEvent> events, Apply&& apply)
{
    for (auto& event : events)
    {
        session.handle(event);
        for (const auto& out : session.take_events())
        {
            if (!apply(out))
            {
                return false;
            }
        }
    }
    return true;
}

} // namespace gsscoop::core
