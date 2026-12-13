#pragma once
// plain data shared by every layer, so no UE4SS or Unreal includes
#include <cstdint>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

using Bytes = std::vector<std::uint8_t>;

// A list the wire writes with a u16 count, for the few that can pass 255 entries. Other lists get a u8 count.
template <class T> struct LongList : std::vector<T>
{
    using std::vector<T>::vector;
};

using PlayerId = std::uint8_t; // 1 = host, 2..k_max_players = clients, 0 = none
using PeerId = std::uint32_t;  // transport-level connection handle

inline constexpr PlayerId k_no_player = 0;
inline constexpr PlayerId k_host_player = 1;
// CustomerTask only: one of the host's workers serves the customer.
inline constexpr PlayerId k_worker_assistant = 255;

using NetId = std::uint32_t; // host-assigned entity id
inline constexpr NetId k_no_entity = 0;

struct Vec3
{
    float x{}, y{}, z{};
};

// Unreal FRotator order and units (degrees).
struct Rot3
{
    float pitch{}, yaw{}, roll{};
};

struct Pose
{
    Vec3 pos;
    Rot3 rot;
    Vec3 vel;

    static constexpr auto k_fields = std::tuple{&Pose::pos, &Pose::rot, &Pose::vel};
};

struct PlayerTransform
{
    PlayerId id{k_no_player};
    std::uint32_t seq{};
    double time{}; // sender clock, seconds
    Pose pose;

    static constexpr auto k_fields =
        std::tuple{&PlayerTransform::id, &PlayerTransform::seq, &PlayerTransform::time, &PlayerTransform::pose};
};

struct PlayerView
{
    PlayerId id{k_no_player};
    std::string name;
    std::optional<int> ping_ms; // round trip; none for ourselves
    bool is_local{};
};

} // namespace gsscoop::core
