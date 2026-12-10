#include "MessageList.h"
#include "Protocol.h"

#include <utility>

namespace gsscoop::core
{

Message::Message(const Message& other) = default;
Message::Message(Message&& other) noexcept = default;
Message& Message::operator=(const Message& other) = default;
Message& Message::operator=(Message&& other) noexcept = default;
Message::~Message() = default;

MessageList::MessageList() = default;
MessageList::MessageList(MessageList&& other) noexcept = default;
MessageList& MessageList::operator=(MessageList&& other) noexcept = default;
MessageList::~MessageList() = default;

void MessageList::push(MessageRef msg)
{
    m_items.push_back(to_message(msg));
}

void MessageList::clear()
{
    m_items.clear();
}

std::size_t MessageList::size() const
{
    return m_items.size();
}

MessageRef MessageList::at(std::size_t index) const
{
    return m_items[index];
}

MessageList MessageList::take()
{
    return std::exchange(*this, {});
}

} // namespace gsscoop::core
