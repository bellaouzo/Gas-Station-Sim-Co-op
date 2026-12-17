#include "Broadcast.h"

#include "Log.h"

#include <string>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/FWeakObjectPtr.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{

using namespace RC::Unreal;

Broadcast::Broadcast(UObject* owner, const wchar_t* delegate) : m_owner(owner)
{
    FProperty* prop = owner ? owner->GetPropertyByNameInChain(delegate) : nullptr;
    if (!prop || !prop->IsA<FMulticastInlineDelegateProperty>())
    {
        return;
    }
    m_signature = static_cast<FMulticastDelegateProperty*>(prop)->GetSignatureFunction().Get();
    if (!m_signature)
    {
        return;
    }
    m_delegate = prop->ContainerPtrToValuePtr<void>(owner);
    m_parms.assign(static_cast<std::size_t>(m_signature->GetParmsSize()), 0);
}

void* Broadcast::slot(std::string_view param, std::size_t size)
{
    if (!m_signature)
    {
        return nullptr;
    }
    const std::wstring wide = widen(param);
    FProperty* prop = m_signature->FindProperty(FName(wide.c_str(), FNAME_Find));
    if (!prop || !prop->HasAnyPropertyFlags(CPF_Parm) || static_cast<std::size_t>(prop->GetSize()) != size)
    {
        return nullptr;
    }
    const auto offset = static_cast<std::size_t>(prop->GetOffset_Internal());
    return offset + size <= m_parms.size() ? m_parms.data() + offset : nullptr;
}

int Broadcast::invoke()
{
    if (!m_signature || !m_delegate || !m_owner || m_owner->IsUnreachable())
    {
        return -1;
    }
    struct Bound
    {
        FWeakObjectPtr object;
        FName function;
    };
    // A handler may bind or unbind while it runs, as with the engine's own copy of the list.
    std::vector<Bound> bound;
    const auto& list = static_cast<FMulticastScriptDelegate*>(m_delegate)->InvocationList;
    for (int32 i = 0; i < list.Num(); ++i)
    {
        bound.push_back({list[i].GetUObjectRef(), list[i].GetFunctionName()});
    }
    int called = 0;
    for (const Bound& b : bound)
    {
        UObject* obj = b.object.Get();
        UFunction* fn = obj && !obj->IsUnreachable() ? obj->GetFunctionByNameInChain(b.function) : nullptr;
        if (!fn || static_cast<std::size_t>(fn->GetParmsSize()) > m_parms.size())
        {
            continue;
        }
        obj->ProcessEvent(fn, m_parms.empty() ? nullptr : m_parms.data());
        ++called;
    }
    return called;
}

} // namespace gsscoop::game
