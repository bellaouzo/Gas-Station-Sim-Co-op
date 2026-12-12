#include "GarbageOrder.h"

namespace gsscoop::core
{

GarbageCheck check_garbage_order(bool queued, bool on_road)
{
    if (queued)
    {
        return GarbageCheck::Queued;
    }
    return on_road ? GarbageCheck::OnRoad : GarbageCheck::Ok;
}

const char* garbage_check_text(GarbageCheck check)
{
    switch (check)
    {
    case GarbageCheck::Ok:
        return "it can be ordered";
    case GarbageCheck::Queued:
        return "a garbage truck is already queued";
    case GarbageCheck::OnRoad:
        return "a garbage truck is already on the road";
    case GarbageCheck::Failed:
        return "the truck couldn't be queued";
    }
    return "unknown";
}

Bytes encode_garbage_refusal(GarbageCheck check)
{
    return Bytes{static_cast<std::uint8_t>(check)};
}

GarbageCheck decode_garbage_refusal(std::span<const std::uint8_t> data)
{
    if (data.size() != 1 || data[0] > static_cast<std::uint8_t>(GarbageCheck::Failed))
    {
        return GarbageCheck::Ok;
    }
    return static_cast<GarbageCheck>(data[0]);
}

bool GarbageAsk::ask(double now)
{
    if (waiting(now))
    {
        return false;
    }
    m_until = now + k_timeout;
    return true;
}

} // namespace gsscoop::core
