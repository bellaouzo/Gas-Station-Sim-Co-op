#pragma once
// The world's streaming sublevels, found by short package name. Game thread only.
#include "core/Every.h"
#include "core/sync/BuildingSync.h"
#include "core/sync/LevelSet.h"

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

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
    // Every streaming sublevel found so far, with its package and state.
    std::vector<core::LevelReading> readings(double now);

  private:
    struct Known
    {
        RC::Unreal::FWeakObjectPtr obj;
        std::string package;
    };

    RC::Unreal::UObject* find(const std::string& level, double now);
    static std::optional<core::StreamState> read_state(RC::Unreal::UObject* obj);
    void rescan(double now);

    std::map<std::string, Known> m_levels; // by lower-case short name
    core::Every m_scan{5.0};
    std::size_t m_last_found{};
};

} // namespace gsscoop::game
