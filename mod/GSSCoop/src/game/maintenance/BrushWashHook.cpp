#include "BrushWashHook.h"

#include "core/BytePattern.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <cstdint>
#include <cstring>
#include <format>
#include <memory>
#include <polyhook2/Detour/x64Detour.hpp>
#include <span>
#include <utility>
#include <Windows.h>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_system = "carwash";

// The start of AWashableCarMesh::ApplyBrushWashes, read from the shipping exe of build 22000268 (at base +
// 0x156a750 there). The stack size, RIP-relative offsets, stack slots and the member offset are left open so a
// rebuild of the game that only moves things around still matches.
constexpr const char* k_pattern = "40 56 57 41 54 41 56 48 81 EC ?? ?? ?? ?? 48 8B 05 ?? ?? ?? ?? 48 33 C4 "
                                  "48 89 84 24 ?? ?? ?? ?? 48 8B F1 4C 8B F2 48 8D 4C 24 ?? FF 15 ?? ?? ?? ?? "
                                  "BA A0 0F 00 00 48 8D 4C 24 ?? FF 15 ?? ?? ?? ?? 45 33 E4 4C 89 A6 ?? ?? ?? ?? "
                                  "41 8B FC 45 39 66 08";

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
        // An FVector2D is two floats, as a WashPoint is.
        g_watcher(static_cast<RC::Unreal::UObject*>(mesh),
                  std::span<const core::WashPoint>(reinterpret_cast<const core::WashPoint*>(uvs->data),
                                                   static_cast<std::size_t>(uvs->num)));
    }
    catch (...)
    {
        if (!std::exchange(g_threw_logged, true))
        {
            log_error(k_system, "the ApplyBrushWashes watcher threw; that spray was not sent");
        }
    }
}

std::span<const std::uint8_t> code_section(HMODULE module)
{
    const auto* base = reinterpret_cast<const std::uint8_t*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section)
    {
        if (std::memcmp(section->Name, ".text", 6) == 0)
        {
            return {base + section->VirtualAddress, section->Misc.VirtualSize};
        }
    }
    return {};
}

// The function's address, or 0 with the reason logged. Two matches count as none: hooking the wrong one would
// corrupt whatever it is.
std::uintptr_t find_apply(HMODULE module)
{
    const auto pattern = core::parse_pattern(k_pattern);
    const auto code = code_section(module);
    if (!pattern || code.empty())
    {
        log_warn(k_system, "can't scan the game's exe for ApplyBrushWashes; another player's spray won't show");
        return 0;
    }
    const auto hits = core::find_pattern(code, *pattern, 2);
    if (hits.size() != 1)
    {
        log_warn(k_system, std::format("ApplyBrushWashes {} in this game build; another player's spray won't show",
                                       hits.empty() ? "wasn't found" : "matched more than one place"));
        return 0;
    }
    return reinterpret_cast<std::uintptr_t>(code.data() + hits[0]);
}

} // namespace

bool install_brush_hook()
{
    if (g_tried)
    {
        return g_detour != nullptr;
    }
    g_tried = true;
    const HMODULE module = GetModuleHandleW(nullptr);
    const std::uintptr_t target = find_apply(module);
    if (target == 0)
    {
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
    log_info(k_system, std::format("found ApplyBrushWashes by its bytes at base + 0x{:x}; watching it",
                                   target - reinterpret_cast<std::uintptr_t>(module)));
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
