#pragma once
// Messages kept to send later. Its members are compiled in Message.cpp, so holding, filling and sending
// one needs no Protocol.h.
#include "MessageRef.h"

#include <cstddef>
#include <vector>

namespace gsscoop::core
{

class MessageList
{
  public:
    class Iterator
    {
      public:
        Iterator(const MessageList& list, std::size_t at) : m_list(&list), m_at(at) {}
        MessageRef operator*() const { return m_list->at(m_at); }
        Iterator& operator++()
        {
            ++m_at;
            return *this;
        }
        bool operator!=(const Iterator& other) const { return m_at != other.m_at; }

      private:
        const MessageList* m_list;
        std::size_t m_at;
    };

    MessageList();
    MessageList(MessageList&& other) noexcept;
    MessageList& operator=(MessageList&& other) noexcept;
    ~MessageList();

    void push(MessageRef msg);
    void clear();
    std::size_t size() const;
    MessageRef at(std::size_t index) const;
    Iterator begin() const { return {*this, 0}; }
    Iterator end() const { return {*this, size()}; }
    // hands the messages over and leaves this list empty
    MessageList take();

  private:
    std::vector<Message> m_items;
};

} // namespace gsscoop::core
