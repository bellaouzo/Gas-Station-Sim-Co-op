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
    Outbox();
    ~Outbox();

    // client only; dropped on the host when flushed, like Session::send_to_host
    void to_host(MessageRef msg, Channel channel = Channel::Reliable);
    // host only
    void broadcast(MessageRef msg, Channel channel = Channel::Reliable);
    void broadcast_except(PlayerId except, MessageRef msg, Channel channel);
    void to_player(PlayerId id, MessageRef msg);

    // Sends everything queued, in order, and empties the queue.
    void flush(Session& session);
    void clear();
    std::size_t size() const;

  private:
    enum class Target
    {
        Host,
        All,
        AllBut,
        Player,
    };
    struct Entry;

    std::vector<Entry> m_queue;
    // the batch being sent; kept so its storage is used again next flush
    std::vector<Entry> m_sending;
};

} // namespace gsscoop::core
