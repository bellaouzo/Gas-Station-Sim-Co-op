#pragma once
// Objects found by a slow search and kept while they live. Game thread only.
#include "core/Every.h"

#include <map>
#include <string>
#include <string_view>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

inline constexpr double k_object_search_interval = 2.0;

// Not destroyed, unreachable, a class default object or an archetype.
bool live_instance(RC::Unreal::UObject* obj);
// The first live instance of a class by short name ("GSSGameState"), subclasses included.
RC::Unreal::UObject* first_live_of(std::wstring_view class_name);

// One object, searched for again at most once per interval while it is missing.
class CachedObject
{
  public:
    explicit CachedObject(double interval = k_object_search_interval) : m_search(interval) {}

    template <class Search> RC::Unreal::UObject* get(double now, Search&& search)
    {
        if (RC::Unreal::UObject* obj = cached())
        {
            return obj;
        }
        if (!m_search.due(now))
        {
            return nullptr;
        }
        RC::Unreal::UObject* found = search();
        m_weak = found ? RC::Unreal::FWeakObjectPtr(found) : RC::Unreal::FWeakObjectPtr();
        return found;
    }
    // the object while it lives, without searching
    RC::Unreal::UObject* cached() const;
    void reset()
    {
        m_weak = RC::Unreal::FWeakObjectPtr();
        m_search.reset();
    }
    // Forgets an object that is alive but no longer the one wanted; the next search waits its turn.
    void drop() { m_weak = RC::Unreal::FWeakObjectPtr(); }

  private:
    RC::Unreal::FWeakObjectPtr m_weak;
    core::Every m_search;
};

// The one live object of a class. Runtime-spawned singletons get a different name on every machine
// (GSSGameState_BP_C_2147482xxx), so they are found by class.
class SingletonCache
{
  public:
    RC::Unreal::UObject* find(std::wstring_view class_name, double now);
    // the object found last time while it lives, without searching
    RC::Unreal::UObject* cached(std::wstring_view class_name) const;
    void clear() { m_slots.clear(); }

  private:
    std::map<std::wstring, CachedObject, std::less<>> m_slots;
};

} // namespace gsscoop::game
