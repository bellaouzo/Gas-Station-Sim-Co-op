#pragma once
// Any one message by reference. Sending and routing take this, so a file needs only the headers of the
// messages it uses and not the whole Message variant in Protocol.h.
#include "core/Types.h"
#include "MsgType.h"

namespace gsscoop::core
{

struct Message;

class MessageRef
{
  public:
    template <class M>
        requires requires { M::k_type; }
    MessageRef(const M& msg) : m_type(M::k_type), m_dir(direction_of<M>()), m_msg(&msg)
    {
    }
    MessageRef(const Message& msg);

    MsgType type() const { return m_type; }
    Direction direction() const { return m_dir; }
    // M must be the type this was made from
    template <class M> const M& as() const { return *static_cast<const M*>(m_msg); }
    template <class M> const M* get_if() const { return m_type == M::k_type ? &as<M>() : nullptr; }

  private:
    MsgType m_type;
    Direction m_dir;
    const void* m_msg;
};

inline Direction direction_of(MessageRef msg)
{
    return msg.direction();
}

Bytes encode(MessageRef msg);
// truncated: a string or list was too long for the wire and was cut short
Bytes encode(MessageRef msg, bool& truncated);

} // namespace gsscoop::core
