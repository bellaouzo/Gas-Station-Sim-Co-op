#pragma once
// Shared by the field mirror and call forwarding. Game thread only.
#include <Unreal/FWeakObjectPtr.hpp>

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// The class or one of its parents has this short name.
bool is_a(RC::Unreal::UObject* obj, std::wstring_view class_name);

// The one live object of a class. Runtime-spawned singletons get a different name on every machine
// (GSSGameState_BP_C_2147482xxx), so they are found by class. A miss is searched again every 2 s.
class SingletonCache
{
  public:
    RC::Unreal::UObject* find(std::wstring_view class_name, double now);
    void clear() { m_slots.clear(); }

  private:
    struct Slot
    {
        RC::Unreal::FWeakObjectPtr weak;
        double next_search{};
    };
    std::map<std::wstring, Slot, std::less<>> m_slots;
};

// Each problem of each entry is logged once per session.
class ProblemLog
{
  public:
    bool first(std::uint16_t entry, int problem) { return m_seen.insert({entry, problem}).second; }
    void clear() { m_seen.clear(); }

  private:
    std::set<std::pair<std::uint16_t, int>> m_seen;
};

// Held while the mod itself writes values or calls a function, so the tables' own hooks leave it alone.
class ReplayScope
{
  public:
    ReplayScope();
    ~ReplayScope();
    ReplayScope(const ReplayScope&) = delete;
    ReplayScope& operator=(const ReplayScope&) = delete;
};
bool replaying();

} // namespace gsscoop::game
