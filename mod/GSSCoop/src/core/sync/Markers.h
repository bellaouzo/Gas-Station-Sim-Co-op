#pragma once
// Markers: a player looks at something, presses the marker key, and every player sees it there for a few
// seconds with that player's name (docs/systems/ui.md, "Markers"). One per player; a new one replaces it.
#include "core/protocol/MarkerMessages.h"
#include "core/Types.h"

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

// How far the marker key looks, in Unreal units (60 m).
inline constexpr float k_marker_reach = 6000.f;

struct MarkerTarget
{
    MarkerKind kind{MarkerKind::Spot};
    std::string detail;
};

// What a looked-at actor is, from its class names: its own first, then its parents'.
MarkerTarget marker_target(const std::vector<std::string>& classes);
// The text shown with a marker ("Pump", "Soft drink", "Shelf: Soft drinks"); empty for a plain spot.
std::string marker_label(MarkerKind kind, std::string_view detail);
// "SoftDrinks" as "Soft drinks".
std::string spaced_words(std::string_view camel);

// The point reach units straight ahead of a view at from.
Vec3 look_end(Vec3 from, Rot3 view, float reach);
// Host: the marker is where the sender could have looked from where its last transform put it, with room
// for the camera height and for the player moving since.
bool marker_in_reach(Vec3 player, Vec3 marker);

struct Marker
{
    PlayerId owner{k_no_player};
    Vec3 pos;
    MarkerKind kind{MarkerKind::Spot};
    std::string detail;
    double placed_at{};
};

class MarkerBoard
{
  public:
    static constexpr double k_lifetime = 8.0;
    static constexpr double k_fade = 1.0; // the end of the lifetime that fades out

    // Replaces the owner's marker.
    void place(Marker marker);
    // False if the owner had none.
    bool clear(PlayerId owner);
    void expire(double now);
    void reset() { m_markers.clear(); }

    // The unexpired ones, oldest first.
    std::vector<Marker> active(double now) const;
    bool has(PlayerId owner, double now) const;
    std::size_t size() const { return m_markers.size(); }

    // 1 for most of its life, down to 0 over the last k_fade seconds.
    static float alpha(const Marker& marker, double now);

  private:
    std::map<PlayerId, Marker> m_markers;
};

// Keeps markers rare: one per player every gap seconds, the rest dropped.
class MarkerGate
{
  public:
    static constexpr double k_send_gap = 0.5;
    // What the host takes from one player; less than k_send_gap, as the network bunches messages up.
    static constexpr double k_host_gap = 0.3;

    explicit MarkerGate(double gap) : m_gap(gap) {}
    bool allow(PlayerId player, double now);
    void forget(PlayerId player) { m_last.erase(player); }
    void reset() { m_last.clear(); }

  private:
    double m_gap;
    std::map<PlayerId, double> m_last;
};

} // namespace gsscoop::core
