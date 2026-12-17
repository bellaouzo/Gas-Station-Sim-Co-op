#include "PoseStream.h"

#include "core/sync/ItemMotion.h"

namespace gsscoop::core
{

PoseStream::Sends PoseStream::offer(const Pose& pose, double now)
{
    Sends out;
    if (!m_any || pose_moved(pose.pos, pose.rot, m_sent.pos, m_sent.rot, 0.1f, 0.2f))
    {
        if (m_skipped)
        {
            // The receiver plays between its last two poses, and the last one it has may be a second
            // old. The resting pose goes out again with the time of the newest sample left out, so the
            // player starts moving from there and then.
            out.items[out.count++] = {m_sent, m_skipped_at};
        }
        m_sent = pose;
        m_sent_moving = pose.vel.x != 0.f || pose.vel.y != 0.f || pose.vel.z != 0.f;
    }
    else if (m_sent_moving || now - m_sent_at >= PoseGate::k_keepalive)
    {
        // The receiver carries the last velocity on, so a stop is sent once with none.
        m_sent.vel = {};
        m_sent_moving = false;
    }
    else
    {
        m_skipped = true;
        m_skipped_at = now;
        return out;
    }
    m_any = true;
    m_skipped = false;
    m_sent_at = now;
    out.items[out.count++] = {m_sent, now};
    return out;
}

} // namespace gsscoop::core
