#pragma once
// A detour on AWashableCarMesh::ApplyBrushWashes. The car wash pistol's spray calls it straight from native
// code every tick (ACarWashPistol::WashLineTrace), so no UFunction hook ever sees it. Game thread only.
#include "core/protocol/CarWashMessages.h"

#include <functional>
#include <span>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// points is the game's own array and only lasts for the call.
using BrushWatcher = std::function<void(RC::Unreal::UObject* mesh, std::span<const core::WashPoint> points)>;

// Finds the function by its bytes and installs the detour once. False, with one log line, when its byte pattern
// matches no place or more than one in this game build.
bool install_brush_hook();
// Sees every ApplyBrushWashes call the game makes, after it ran; the mod's own calls are left out. An empty
// watcher stops it.
void set_brush_watcher(BrushWatcher watcher);

// ApplyBrushWashes calls made while one of these lives are the mod's.
class ModBrushCalls
{
  public:
    ModBrushCalls();
    ~ModBrushCalls();
    ModBrushCalls(const ModBrushCalls&) = delete;
    ModBrushCalls& operator=(const ModBrushCalls&) = delete;
};

} // namespace gsscoop::game
