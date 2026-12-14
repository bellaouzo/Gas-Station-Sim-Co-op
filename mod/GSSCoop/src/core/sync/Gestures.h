#pragma once
// What a player's puppet plays when that player picks something up, puts it down or uses something
// (docs/systems/interaction.md, "Interaction animations"). In first person the game shows no body animation
// for any of these, so puppets borrow the employees' and customers' third-person ones.
#include "core/protocol/PlayerMessages.h"
#include "core/sync/BodyAnimPick.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

// One sequence per body skeleton (the older NPC one, then the newer male and female), each with the
// montage whose slot it plays in. Empty for none.
std::span<const BodyAnim> gesture_anims(Gesture gesture);
// Scan and Fuel loop for as long as the player stays at the register or pump; the rest play once.
bool gesture_loops(Gesture gesture);
std::string_view gesture_name(Gesture gesture);

// View pitch in degrees, up positive, as -90 to 90 or 0 to 360. Below k_low_pitch the player reaches for
// the floor, above k_high_pitch for a high shelf.
inline constexpr float k_low_pitch = -35.f;
inline constexpr float k_high_pitch = 12.f;
Gesture pick_up_gesture(float pitch);
Gesture put_down_gesture(float pitch);

// The local player's hands from one frame to the next: a product or trash coming into them is a pickup,
// and one leaving them a put-down once a shelf took it, or a throw if it still exists k_settle later.
class HandWatch
{
  public:
    static constexpr double k_settle = 0.2;

    // held: the item in hand as an opaque key, 0 for none. last_exists: the last item held still exists.
    // pitch is only read when held changes. The first step only looks, so an item already in hand at the
    // start isn't a pickup.
    std::optional<Gesture> step(std::uint64_t held, bool last_exists, float pitch, double now);
    // A release waits to see whether its item goes; step every frame until it is told.
    bool settling() const { return m_release_at >= 0.0; }
    void reset() { *this = HandWatch{}; }

  private:
    std::uint64_t m_held{};
    bool m_started{};
    double m_release_at{-1.0};
    float m_release_pitch{};
};

enum class Hands : std::uint8_t
{
    Empty,
    Item,     // a product or trash
    TrashBag, // the bag tool
    Tool,     // any other tool
};

// A click with the use button on target, given as its class names (its own first, then its parents').
// nullopt for nothing, and for clicks that show some other way: picking up and putting down
// (HandWatch), registers and pumps (Scan, Fuel), people, and tools with their own use motion.
std::optional<Gesture> click_gesture(const std::vector<std::string>& target, Hands hands);

// Keeps gestures rare: one at most every k_gap seconds, the rest dropped.
class GestureGate
{
  public:
    static constexpr double k_gap = 0.35;
    bool allow(double now);
    void reset() { m_last = -1.0; }

  private:
    double m_last{-1.0};
};

} // namespace gsscoop::core
