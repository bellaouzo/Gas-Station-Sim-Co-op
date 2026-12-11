#include "BrushWashHook.h"

#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <array>
#include <cstdint>
#include <cstring>
#include <format>
#include <memory>
#include <polyhook2/Detour/x64Detour.hpp>
#include <utility>
#include <Windows.h>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_system = "carwash";

// AWashableCarMesh::ApplyBrushWashes in build 22000268, from the module base, and its first bytes. The exec
// thunk and WashLineTrace both reach it with a plain call.
constexpr std::uintptr_t k_rva = 0x156a750;
constexpr std::array<std::uint8_t, 16> k_prologue{0x40, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x48,
                                                  0x81, 0xec, 0xb8, 0x00, 0x00, 0x00, 0x48, 0x8b};

using ApplyFn = void (*)(void* mesh, const RawArray* uvs);

std::uint64_t g_original = 0;
std::unique_ptr<PLH::x64Detour> g_detour;
BrushWatcher g_watcher;
int g_mod_depth = 0;
bool g_tried = false;
bool g_threw_logged = false;

void on_apply(void* mesh, const RawArray* uvs)
{
    reinterpret_cast<ApplyFn>(g_original)(mesh, uvs);
    if (g_mod_depth > 0 || !g_watcher || !uvs || !uvs->data || uvs->num <= 0)
    {
        return;
    }
    // Called from the game's native code, so nothing may unwind out of here.
    try
    {
        std::vector<core::WashPoint> points(static_cast<std::size_t>(uvs->num));
        std::memcpy(points.data(), uvs->data, points.size() * sizeof(core::WashPoint));
        g_watcher(static_cast<RC::Unreal::UObject*>(mesh), points);
    }
    catch (...)
    {
        if (!std::exchange(g_threw_logged, true))
        {
            log_error(k_system, "the ApplyBrushWashes watcher threw; that spray was not sent");
        }
    }
}

} // namespace

bool install_brush_hook()
{
    if (g_tried)
    {
        return g_detour != nullptr;
    }
    g_tried = true;
    const auto base = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    const std::uintptr_t target = base + k_rva;
    if (std::memcmp(reinterpret_cast<const void*>(target), k_prologue.data(), k_prologue.size()) != 0)
    {
        log_warn(k_system, "ApplyBrushWashes isn't where build 22000268 has it; another player's spray won't show");
        return false;
    }
    auto detour = std::make_unique<PLH::x64Detour>(static_cast<std::uint64_t>(target),
                                                   reinterpret_cast<std::uint64_t>(&on_apply), &g_original);
    if (!detour->hook())
    {
        log_warn(k_system, "couldn't detour ApplyBrushWashes; another player's spray won't show");
        return false;
    }
    g_detour = std::move(detour);
    log_info(k_system, std::format("watching ApplyBrushWashes at 0x{:x}", target));
    return true;
}

void set_brush_watcher(BrushWatcher watcher)
{
    g_watcher = std::move(watcher);
}

ModBrushCalls::ModBrushCalls()
{
    ++g_mod_depth;
}

ModBrushCalls::~ModBrushCalls()
{
    --g_mod_depth;
}

} // namespace gsscoop::game
