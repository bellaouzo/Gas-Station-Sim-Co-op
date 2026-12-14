#pragma once
// Eases a replica car into a pose the host jumped it to after it stood still (the game snaps a parked
// car onto a lift or into a wash bay), instead of showing the jump in one frame.
#include "core/Types.h"

namespace gsscoop::core
{

class SettleBlend
{
  public:
    static constexpr double k_still_for = 0.25;
    static constexpr float k_min_jump_cm = 3.f;
    static constexpr float k_min_jump_deg = 2.f;
    static constexpr float k_max_jump_cm = 400.f; // further than this is a real teleport, shown at once
    static constexpr double k_blend_time = 0.5;

    // sampled: the interpolated pose for now; newest: the newest pose the host sent.
    Pose apply(const Pose& sampled, const Pose& newest, double now);
    // How far the jump that began easing in the last apply() goes, in cm; 0 if none began.
    float started_jump() const { return m_started_jump; }
    // Shows the next pose as it comes, as for the first one, so a teleport isn't eased in.
    void reset()
    {
        m_has = false;
        m_blending = false;
    }

  private:
    Pose m_out;
    Pose m_last;
    Pose m_from;
    double m_still_since{};
    double m_blend_start{};
    float m_started_jump{};
    bool m_has{};
    bool m_blending{};
};

} // namespace gsscoop::core
