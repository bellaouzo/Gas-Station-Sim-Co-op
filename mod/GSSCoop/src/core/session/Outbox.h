#pragma once
// Messages the sync systems want sent, queued in order and handed to the session in one go. Lets code
// without a session at hand (hook callbacks, the UI) queue messages too.
#include "Session.h"

#include <cstddef>
#include <vector>

namespace gsscoop::core
{

class Outbox
{
  public:
    // client only; dropped on the host when flushed, like Session::send_to_host
    void to_host(Message msg, Channel channel = Channel::Reliable);
    // host only
    void broadcast(Message msg, Channel channel = Channel::Reliable);
    void broadcast_except(PlayerId except, Message msg, Channel channel);
    void to_player(PlayerId id, Message msg);

    // Sends everything queued, in order, and empties the queue.
    void flush(Session& session);
    void clear() { m_queue.clear(); }
    std::size_t size() const { return m_queue.size(); }

  private:
    enum class Target
    {
        Host,
        All,
        AllBut,
        Player,
    };

    struct Entry
    {
        Target target;
        PlayerId player;
        Channel channel;
        Message msg;
    };

    std::vector<Entry> m_queue;
};

} // namespace gsscoop::core
