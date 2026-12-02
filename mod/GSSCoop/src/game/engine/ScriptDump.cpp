#include "ScriptDump.h"

#include "Log.h"

#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FProperty.hpp>
#include <Unreal/UFunction.hpp>

#include <cstdint>
#include <cstring>
#include <format>
#include <map>
#include <string>

namespace gsscoop::game
{

using namespace RC::Unreal;

namespace
{

struct Names
{
    std::map<std::uintptr_t, std::string> pointers;   // FProperty* and UFunction* in the bytecode
    std::map<std::uint32_t, std::string> functions;   // FName index of functions called by name
};

void add_struct(Names& names, UStruct* scope, const std::string& prefix)
{
    for (FProperty* p : TFieldRange<FProperty>(scope, EFieldIterationFlags::IncludeDeprecated))
    {
        names.pointers[reinterpret_cast<std::uintptr_t>(p)] = prefix + narrow(p->GetName());
    }
    for (UFunction* f : TFieldRange<UFunction>(scope, EFieldIterationFlags::None))
    {
        const std::string name = prefix + narrow(f->GetName()) + "()";
        names.pointers[reinterpret_cast<std::uintptr_t>(f)] = name;
        names.functions[f->GetNamePrivate().GetComparisonIndex().ToUnstableInt()] = name;
    }
}

} // namespace

void log_script(std::string_view system, UFunction* function, std::initializer_list<UStruct*> scopes)
{
    if (!function)
    {
        return;
    }
    Names names;
    add_struct(names, function, "local ");
    for (UStruct* scope : scopes)
    {
        for (UStruct* s = scope; s; s = s->GetSuperStruct())
        {
            add_struct(names, s, narrow(s->GetName()) + ".");
        }
    }
    const auto& script = function->GetScript();
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(script.GetData());
    const auto size = static_cast<std::size_t>(script.Num());
    log_info(system, std::format("bytecode of {} ({} bytes)", narrow(function->GetFullName()), size));
    for (std::size_t row = 0; row < size; row += 32)
    {
        std::string hex;
        for (std::size_t i = row; i < size && i < row + 32; ++i)
        {
            hex += std::format("{:02x}", bytes[i]);
        }
        log_info(system, std::format("  {:04x} {}", row, hex));
    }
    for (std::size_t i = 0; i + 8 <= size; ++i)
    {
        std::uintptr_t pointer{};
        std::memcpy(&pointer, bytes + i, sizeof(pointer));
        if (const auto it = names.pointers.find(pointer); it != names.pointers.end())
        {
            log_info(system, std::format("  at {:04x}: {}", i, it->second));
            continue;
        }
        std::uint32_t index{};
        std::uint32_t number{};
        std::memcpy(&index, bytes + i, sizeof(index));
        if (i + 12 <= size)
        {
            std::memcpy(&number, bytes + i + 8, sizeof(number));
        }
        if (const auto it = names.functions.find(index); it != names.functions.end() && number == 0 && index != 0)
        {
            log_info(system, std::format("  at {:04x}: name {}", i, it->second));
        }
    }
}

} // namespace gsscoop::game
