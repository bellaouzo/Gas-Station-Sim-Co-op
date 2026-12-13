#include "HammerEditSync.h"

#include "core/protocol/Fields.h"
#include "core/Rotation.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <tuple>

namespace gsscoop::core
{
namespace
{

constexpr float k_point_distance = 1.f; // cm
constexpr float k_point_turn = 0.5f;    // degrees

struct QueueArgs
{
    std::vector<QueuePoint> points;

    static constexpr auto k_fields = std::tuple{&QueueArgs::points};
    bool valid() const { return !points.empty() && points.size() <= k_max_queue_points; }
};

template <class T> Bytes encode_fields(const T& value)
{
    ByteWriter w;
    write(w, value);
    return w.take();
}

template <class T> std::optional<T> decode_fields(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    T value;
    if (!read(r, value) || !r.ok() || !r.at_end())
    {
        return std::nullopt;
    }
    return value;
}

bool same_point(const QueuePoint& a, const QueuePoint& b)
{
    const float dx = a.pos.x - b.pos.x;
    const float dy = a.pos.y - b.pos.y;
    const float dz = a.pos.z - b.pos.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz) <= k_point_distance && turn_between(a.rot, b.rot) <= k_point_turn;
}

} // namespace

Bytes encode_roof_arg(const RoofLevelMsg& roof)
{
    return encode_fields(roof);
}

std::optional<RoofLevelMsg> decode_roof_arg(std::span<const std::uint8_t> data)
{
    return decode_fields<RoofLevelMsg>(data);
}

Bytes encode_floor_arg(const FloorMaterialMsg& floor)
{
    return encode_fields(floor);
}

std::optional<FloorMaterialMsg> decode_floor_arg(std::span<const std::uint8_t> data)
{
    return decode_fields<FloorMaterialMsg>(data);
}

Bytes encode_queue_arg(const std::vector<QueuePoint>& points)
{
    return encode_fields(QueueArgs{points});
}

std::optional<std::vector<QueuePoint>> decode_queue_arg(std::span<const std::uint8_t> data)
{
    auto args = decode_fields<QueueArgs>(data);
    return args ? std::optional<std::vector<QueuePoint>>(std::move(args->points)) : std::nullopt;
}

bool is_roof_level(std::string_view level)
{
    if (const auto slash = level.rfind('/'); slash != std::string_view::npos)
    {
        level.remove_prefix(slash + 1);
    }
    constexpr std::string_view k_prefix = "roof_";
    return level.size() > k_prefix.size() &&
           std::equal(k_prefix.begin(), k_prefix.end(), level.begin(),
                      [](char a, char b) { return a == std::tolower(static_cast<unsigned char>(b)); });
}

const char* floor_tag(std::uint8_t kind)
{
    return kind == 0 ? "GasStationFloor" : "ToiletFloor";
}

bool same_value(const std::string& a, const std::string& b)
{
    return a == b;
}

bool same_value(const std::vector<QueuePoint>& a, const std::vector<QueuePoint>& b)
{
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), same_point);
}

} // namespace gsscoop::core
