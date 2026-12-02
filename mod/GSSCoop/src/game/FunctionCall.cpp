#include "FunctionCall.h"

#include "Log.h"

#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UFunction.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{

using namespace RC::Unreal;

FunctionCall::FunctionCall(UObject* self, const wchar_t* function_name) : m_self(self)
{
    if (!self)
    {
        return;
    }
    m_function = self->GetFunctionByNameInChain(function_name);
    if (m_function)
    {
        m_parms.assign(static_cast<std::size_t>(m_function->GetParmsSize()), 0);
    }
}

void* FunctionCall::slot(std::string_view param, std::size_t size) const
{
    if (!m_function)
    {
        return nullptr;
    }
    const std::wstring wide = widen(param);
    FProperty* prop = m_function->FindProperty(FName(wide.c_str(), FNAME_Find));
    if (!prop || !prop->HasAnyPropertyFlags(CPF_Parm) || static_cast<std::size_t>(prop->GetSize()) != size ||
        prop->GetOffset_Internal() + size > m_parms.size())
    {
        return nullptr;
    }
    return m_parms.data() + prop->GetOffset_Internal();
}

bool FunctionCall::invoke()
{
    if (!m_function || !m_self || m_self->IsUnreachable())
    {
        return false;
    }
    m_self->ProcessEvent(m_function, m_parms.empty() ? nullptr : m_parms.data());
    return true;
}

} // namespace gsscoop::game
