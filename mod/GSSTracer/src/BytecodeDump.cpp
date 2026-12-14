#include "BytecodeDump.h"

#include "TracerLog.h"
#include "TraceText.h"

#include <cstdint>
#include <cstring>
#include <format>
#include <fstream>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FProperty.hpp>
#include <Unreal/UFunction.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsstracer
{

using namespace RC::Unreal;

namespace
{

// Opcodes that are followed by a function FName (UE 4.27 EExprToken).
constexpr std::uint8_t k_virtual_function = 0x1B;
constexpr std::uint8_t k_local_virtual_function = 0x45;

struct Names
{
    std::unordered_map<std::uintptr_t, std::string> functions;  // UFunction* to Class:Function
    std::unordered_map<std::uintptr_t, std::string> properties; // FProperty* to Owner.Property
    std::unordered_map<std::uint32_t, std::string> by_name;     // FName index to Function
};

std::string short_owner(UStruct* s)
{
    return s ? narrow(s->GetName()) : std::string("?");
}

void collect(Names& names, UObject* obj)
{
    if (obj->IsA<UFunction>())
    {
        auto* f = static_cast<UFunction*>(obj);
        auto* outer = obj->GetOuterPrivate();
        const std::string fn = narrow(f->GetName());
        names.functions[reinterpret_cast<std::uintptr_t>(f)] =
            (outer ? narrow(outer->GetName()) : std::string("?")) + ":" + fn;
        names.by_name[f->GetNamePrivate().GetComparisonIndex().ToUnstableInt()] = fn;
    }
    if (obj->IsA<UStruct>())
    {
        auto* s = static_cast<UStruct*>(obj);
        const std::string owner = short_owner(s);
        for (FProperty* p : TFieldRange<FProperty>(s, EFieldIterationFlags::IncludeDeprecated))
        {
            names.properties[reinterpret_cast<std::uintptr_t>(p)] = owner + "." + narrow(p->GetName());
        }
    }
}

struct Ref
{
    std::size_t at;
    const char* kind; // call, vcall or prop
    std::string name;
};

std::vector<Ref> find_refs(const Names& names, UFunction* f)
{
    std::vector<Ref> refs;
    const auto& script = f->GetScript();
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(script.GetData());
    const auto size = static_cast<std::size_t>(script.Num());
    for (std::size_t i = 0; i + 8 <= size; ++i)
    {
        std::uintptr_t ptr{};
        std::memcpy(&ptr, bytes + i, sizeof(ptr));
        if (const auto it = names.functions.find(ptr); it != names.functions.end())
        {
            refs.push_back({i, "call", it->second});
            continue;
        }
        if (const auto it = names.properties.find(ptr); it != names.properties.end())
        {
            refs.push_back({i, "prop", it->second});
            continue;
        }
        if ((bytes[i] == k_virtual_function || bytes[i] == k_local_virtual_function) && i + 13 <= size)
        {
            std::uint32_t index{};
            std::uint32_t number{};
            std::memcpy(&index, bytes + i + 1, sizeof(index));
            std::memcpy(&number, bytes + i + 9, sizeof(number));
            if (const auto it = names.by_name.find(index); it != names.by_name.end() && number == 0 && index != 0)
            {
                refs.push_back({i, "vcall", it->second});
            }
        }
    }
    return refs;
}

struct Refs
{
    std::set<std::string> calls;
    std::set<std::string> by_name;
    std::set<std::string> props;
};

Refs scan(const Names& names, UFunction* f)
{
    Refs refs;
    for (const Ref& r : find_refs(names, f))
    {
        auto& into = r.kind[0] == 'c' ? refs.calls : r.kind[0] == 'v' ? refs.by_name : refs.props;
        into.insert(r.name);
    }
    return refs;
}

void write_script(std::ofstream& out, const Names& names, UFunction* f)
{
    const auto& script = f->GetScript();
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(script.GetData());
    const auto size = static_cast<std::size_t>(script.Num());
    out << "function " << narrow(f->GetPathName()) << std::format(" ({} bytes)\n\n", size);
    for (std::size_t row = 0; row < size; row += 32)
    {
        out << std::format("  {:04x} ", row);
        for (std::size_t i = row; i < size && i < row + 32; ++i)
        {
            out << std::format("{:02x}", bytes[i]);
        }
        out << "\n";
    }
    out << "\n";
    for (const Ref& r : find_refs(names, f))
    {
        out << std::format("  at {:04x}: {} {}\n", r.at, r.kind, r.name);
    }
}

std::string file_name(const std::string& class_name, std::unordered_set<std::string>& used)
{
    std::string name = class_name;
    for (int n = 2; used.contains(name); ++n)
    {
        name = class_name + "_" + std::to_string(n);
    }
    used.insert(name);
    return name + ".txt";
}

} // namespace

bool dump_function_script(std::string_view function_path, const std::filesystem::path& out_file)
{
    const auto colon = function_path.find(':');
    const auto dot = function_path.rfind('.', colon);
    if (colon == std::string_view::npos || dot == std::string_view::npos)
    {
        return false;
    }
    const std::string short_name(function_path.substr(dot + 1));
    Names names;
    UFunction* target = nullptr;
    UObjectGlobals::ForEachUObject([&](UObject* obj, int32, int32) {
        if (!obj)
        {
            return RC::LoopAction::Continue;
        }
        collect(names, obj);
        if (!target && obj->IsA<UFunction>() && names.functions[reinterpret_cast<std::uintptr_t>(obj)] == short_name &&
            narrow(obj->GetPathName()) == function_path)
        {
            target = static_cast<UFunction*>(obj);
        }
        return RC::LoopAction::Continue;
    });
    if (!target)
    {
        return false;
    }
    std::ofstream out(out_file);
    write_script(out, names, target);
    return static_cast<bool>(out);
}

int dump_blueprint_bytecode(const std::filesystem::path& out_dir)
{
    Names names;
    std::vector<UClass*> classes;
    UObjectGlobals::ForEachUObject([&](UObject* obj, int32, int32) {
        if (!obj)
        {
            return RC::LoopAction::Continue;
        }
        collect(names, obj);
        if (obj->IsA<UClass>() && narrow(obj->GetPathName()).starts_with("/Game/"))
        {
            classes.push_back(static_cast<UClass*>(obj));
        }
        return RC::LoopAction::Continue;
    });

    std::filesystem::create_directories(out_dir);
    std::unordered_set<std::string> used;
    int written = 0;
    for (UClass* cls : classes)
    {
        const std::string class_name = narrow(cls->GetName());
        if (class_name.starts_with("SKEL_") || class_name.starts_with("REINST_"))
        {
            continue;
        }
        std::ofstream out(out_dir / file_name(class_name, used));
        if (!out)
        {
            continue;
        }
        const auto* super = cls->GetSuperStruct();
        out << "class " << narrow(cls->GetPathName()) << "\n";
        out << "parent " << (super ? narrow(super->GetPathName()) : std::string("none")) << "\n";
        for (UFunction* f : TFieldRange<UFunction>(cls, EFieldIterationFlags::None))
        {
            const Refs refs = scan(names, f);
            const std::string locals = narrow(f->GetName()) + ".";
            out << "\nfunction " << class_name << ":" << narrow(f->GetName())
                << std::format(" ({} bytes)\n", f->GetScript().Num());
            for (const auto& c : refs.calls)
            {
                out << "  call " << c << "\n";
            }
            for (const auto& c : refs.by_name)
            {
                out << "  vcall " << c << "\n";
            }
            for (const auto& p : refs.props)
            {
                if (p.starts_with(locals))
                {
                    continue;
                }
                out << "  prop " << p << "\n";
            }
        }
        ++written;
    }
    log_info(std::format("bytecode: {} classes written to {} ({} functions, {} properties known)", written,
                         narrow(out_dir.wstring()), names.functions.size(), names.properties.size()));
    return written;
}

} // namespace gsstracer
