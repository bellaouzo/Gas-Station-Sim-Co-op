#include "PlaceStride.h"

#include <algorithm>

namespace gsscoop::core
{

int place_stride(const Vec3& viewer, const Vec3& pos, double frame_seconds)
{
    const float dx = pos.x - viewer.x;
    const float dy = pos.y - viewer.y;
    const float dz = pos.z - viewer.z;
    const float far2 = dx * dx + dy * dy + dz * dz;
    if (far2 < k_place_near_cm * k_place_near_cm || frame_seconds <= 0.0)
    {
        return 1;
    }
    const double interval = far2 < k_place_far_cm * k_place_far_cm ? k_place_mid_interval : k_place_far_interval;
    // The quarter frame keeps 60 fps, whose frames are a little under or over 1/60 s, on one stride.
    const int stride = static_cast<int>(interval / frame_seconds + 0.25);
    return std::clamp(stride, 1, k_place_max_stride);
}

} // namespace gsscoop::core
