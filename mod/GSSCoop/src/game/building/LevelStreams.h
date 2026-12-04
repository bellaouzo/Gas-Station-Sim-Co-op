#pragma once
// The world's streaming sublevels, found by short package name. Game thread only.
#include "core/Every.h"
#include "core/sync/BuildingSync.h"

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class LevelStreams
{
  public:
    void reset();

    // What the world wants for the level (bShouldBeLoaded, bShouldBeVisible); nullopt if there is none.
    std::optional<core::StreamState> state(const std::string& level, double now);
    // SetShouldBeLoaded / SetShouldBeVisible, in the order that keeps a shown level loaded.
    bool apply(const std::string& level, core::StreamState state, double now);

  private:
    RC::Unreal::UObject* find(const std::string& level, double now);
    void rescan(double now);

    std::map<std::string, RC::Unreal::FWeakObjectPtr> m_levels; // by lower-case short name
    core::Every m_scan{5.0};
    std::size_t m_last_found{};
};

} // namespace gsscoop::game
