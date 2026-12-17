// HookCall: a hooked call's function and its parameters by name.
#include "HookRegistry.h"
#include "Log.h"
#include "ObjectLookup.h"

#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/FFrame.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UFunction.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{

using namespace RC::Unreal;

UFunction* HookCall::function() const
{
    return m_entry.function;
}

const std::string& HookCall::path() const
{
    return m_entry.path;
}

void* HookCall::param_ptr(std::string_view name, std::size_t size) const
{
    if (!m_locals || !m_entry.function)
    {
        return nullptr;
    }
    auto it = m_entry.params.find(name);
    if (it == m_entry.params.end())
    {
        HookEntry::ParamSlot slot;
        const std::wstring wide = widen(name);
        FProperty* prop = m_entry.function->FindProperty(FName(wide.c_str(), FNAME_Find));
        if (!prop || !prop->HasAnyPropertyFlags(CPF_Parm))
        {
            log_error("hooks", std::format("{}: '{}' has no parameter '{}'", m_entry.system, m_entry.path, name));
        }
        else if (static_cast<std::size_t>(prop->GetSize()) != size)
        {
            log_error("hooks", std::format("{}: '{}' parameter '{}' is {} bytes, read as {}", m_entry.system,
                                           m_entry.path, name, prop->GetSize(), size));
        }
        else
        {
            slot.offset = prop->GetOffset_Internal();
            slot.size = prop->GetSize();
        }
        it = m_entry.params.emplace(std::string(name), slot).first;
    }
    return it->second.offset < 0 ? nullptr : m_locals + it->second.offset;
}

void* HookCall::out_ptr(std::string_view name, std::size_t size) const
{
    void* local = param_ptr(name, size);
    if (!local || !m_frame)
    {
        return local;
    }
    const std::wstring wide = widen(name);
    FProperty* prop = m_entry.function->FindProperty(FName(wide.c_str(), FNAME_Find));
    if (!prop || !prop->HasAnyPropertyFlags(CPF_OutParm))
    {
        return local;
    }
    // Null when the caller passed no variable for it: then nothing the caller reads can be set.
    return FindOutParamValueAddress(*m_frame, prop);
}

} // namespace gsscoop::game
