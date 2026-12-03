#include "BytecodeDump.h"

#include "TraceText.h"
#include "TracerLog.h"

#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FProperty.hpp>
#include <Unreal/UFunction.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <cstdint>
#include <cstring>
#include <format>
#include <fstream>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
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
    std::unordered_map<std::uintptr_t, std::string> functions;   // UFunction* to Class:Function
    std::unordered_map<std::uintptr_t, std::string> properties;  // FProperty* to Owner.Property
    std::unordered_map<std::uint32_t, std::string> by_name;      // FName index to Function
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

struct Refs
{
    std::set<std::string> calls;
    std::set<std::string> by_name;
    std::set<std::string> props;
};

Refs scan(const Names& names, UFunction* f)
{
    Refs refs;
    const auto& script = f->GetScript();
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(script.GetData());
    const auto size = static_cast<std::size_t>(script.Num());
    for (std::size_t i = 0; i + 8 <= size; ++i)
    {
        std::uintptr_t ptr{};
        std::memcpy(&ptr, bytes + i, sizeof(ptr));
        if (const auto it = names.functions.find(ptr); it != names.functions.end())
        {
            refs.calls.insert(it->second);
            continue;
        }
        if (const auto it = names.properties.find(ptr); it != names.properties.end())
        {
            refs.props.insert(it->second);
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
                refs.by_name.insert(it->second);
            }
        }
    }
    return refs;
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
