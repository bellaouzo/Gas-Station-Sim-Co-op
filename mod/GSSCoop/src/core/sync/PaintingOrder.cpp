#include "PaintingOrder.h"

namespace gsscoop::core
{

float repaint_cost(std::int32_t station_level)
{
    if (station_level <= 5)
    {
        return 500.f;
    }
    return 100.f * static_cast<float>(station_level - 1);
}

PaintingCheck check_painting_order(bool queued, bool on_road, float money, float cost, bool paid)
{
    if (queued)
    {
        return PaintingCheck::Queued;
    }
    if (on_road)
    {
        return PaintingCheck::OnRoad;
    }
    return paid || money >= cost ? PaintingCheck::Ok : PaintingCheck::NoMoney;
}

const char* painting_check_text(PaintingCheck check)
{
    switch (check)
    {
    case PaintingCheck::Ok:
        return "it can be ordered";
    case PaintingCheck::Queued:
        return "the painters are already queued";
    case PaintingCheck::OnRoad:
        return "the painters are already on the road";
    case PaintingCheck::NoMoney:
        return "not enough money";
    case PaintingCheck::Failed:
        return "the painters couldn't be ordered";
    }
    return "unknown";
}

Bytes encode_painting_args(bool paid)
{
    return Bytes{static_cast<std::uint8_t>(paid ? 1 : 0)};
}

std::optional<bool> decode_painting_args(std::span<const std::uint8_t> args)
{
    if (args.size() != 1 || args[0] > 1)
    {
        return std::nullopt;
    }
    return args[0] == 1;
}

Bytes encode_painting_refusal(PaintingCheck check)
{
    return Bytes{static_cast<std::uint8_t>(check)};
}

PaintingCheck decode_painting_refusal(std::span<const std::uint8_t> data)
{
    if (data.size() != 1 || data[0] > static_cast<std::uint8_t>(PaintingCheck::Failed))
    {
        return PaintingCheck::Ok;
    }
    return static_cast<PaintingCheck>(data[0]);
}

} // namespace gsscoop::core
