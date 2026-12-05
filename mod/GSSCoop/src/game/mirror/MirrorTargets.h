#pragma once
// Shared by the field mirror and call forwarding. Game thread only.
#include "game/engine/CachedObject.h"

#include <cstdint>
#include <functional>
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
