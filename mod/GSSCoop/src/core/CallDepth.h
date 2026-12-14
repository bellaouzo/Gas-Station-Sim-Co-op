#pragma once
#include <cstdint>

namespace gsscoop::core
{

// How many calls of a hooked function are running: raised in its pre hook, lowered in its post hook. A post
// hook can be missed (the hook was detached for a map load mid-call), and a game call never spans frames,
// so a raise only counts in the frame it was made in.
class CallDepth
{
  public:
    void enter(std::uint64_t frame)
    {
        if (frame != m_frame)
        {
            m_frame = frame;
            m_depth = 0;
        }
        ++m_depth;
    }

    // false if there was nothing to lower in this frame
    bool leave(std::uint64_t frame)
    {
        if (frame != m_frame || m_depth == 0)
        {
            return false;
        }
        --m_depth;
        return true;
    }

    int depth(std::uint64_t frame) const { return frame == m_frame ? m_depth : 0; }
    bool inside(std::uint64_t frame) const { return depth(frame) > 0; }
    void reset() { m_depth = 0; }

  private:
    std::uint64_t m_frame{};
    int m_depth{};
};

} // namespace gsscoop::core
