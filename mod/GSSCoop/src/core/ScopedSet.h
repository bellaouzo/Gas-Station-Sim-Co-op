#pragma once
#include <utility>

namespace gsscoop::core
{

// Sets a variable for a scope and puts the old value back when the scope ends, however it is left.
template <class T> class ScopedSet
{
  public:
    template <class U>
    ScopedSet(T& target, U&& value) : m_target(&target), m_old(std::exchange(target, std::forward<U>(value)))
    {
    }
    ~ScopedSet() { restore(); }
    ScopedSet(const ScopedSet&) = delete;
    ScopedSet& operator=(const ScopedSet&) = delete;

    // puts the old value back before the scope ends
    void restore()
    {
        if (m_target)
        {
            *std::exchange(m_target, nullptr) = std::move(m_old);
        }
    }

  private:
    T* m_target;
    T m_old;
};

template <class T, class U> ScopedSet(T&, U&&) -> ScopedSet<T>;

} // namespace gsscoop::core
