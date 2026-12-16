#include "FunctionCall.h"

#include "Log.h"

#include <functional>
#include <unordered_map>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/FWeakObjectPtr.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UFunction.hpp>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{

using namespace RC::Unreal;

struct ResolvedFunction
{
    struct ParamSlot
    {
        int offset{-1};
        int size{};
    };

    // Both are checked on every lookup: a streamed sublevel can free a Blueprint class without a map
    // load, and a new class can then reuse its address.
    FWeakObjectPtr owner;
    FWeakObjectPtr weak;
    UFunction* function{};
    std::size_t parms_size{};
    std::map<std::string, ParamSlot, std::less<>> params;
};

namespace
{

struct CacheKey
{
    const UStruct* owner;
    std::wstring name;
};

struct CacheKeyView
{
    const UStruct* owner;
    std::wstring_view name;
};

struct CacheKeyHash
{
    using is_transparent = void;

    template <class K> std::size_t operator()(const K& key) const
    {
        const std::size_t owner = std::hash<const UStruct*>{}(key.owner);
        return owner ^ (std::hash<std::wstring_view>{}(key.name) + 0x9e3779b97f4a7c15ull + (owner << 6) + (owner >> 2));
    }
};

struct CacheKeyEqual
{
    using is_transparent = void;

    template <class A, class B> bool operator()(const A& a, const B& b) const
    {
        return a.owner == b.owner && std::wstring_view(a.name) == std::wstring_view(b.name);
    }
};

std::unordered_map<CacheKey, std::shared_ptr<ResolvedFunction>, CacheKeyHash, CacheKeyEqual> g_cache;

// Where GetFunctionByNameInChain searches: the object itself when it is a struct, else its class.
UStruct* function_owner(UObject* self)
{
    UClass* cls = self->GetClassPrivate();
    if (cls && cls->HasAllCastFlags(static_cast<EClassCastFlags>(UStruct::StaticClassCastFlags())))
    {
        return static_cast<UStruct*>(self);
    }
    return cls;
}

bool still_valid(const ResolvedFunction& entry, const UStruct* owner)
{
    return entry.owner.Get() == owner && (!entry.function || entry.weak.Get() == entry.function);
}

std::shared_ptr<ResolvedFunction> resolve(UObject* self, UStruct* owner, const wchar_t* function_name)
{
    auto entry = std::make_shared<ResolvedFunction>();
    entry->owner = FWeakObjectPtr(owner);
    entry->function = self->GetFunctionByNameInChain(function_name);
    if (entry->function)
    {
        entry->weak = FWeakObjectPtr(entry->function);
        entry->parms_size = static_cast<std::size_t>(entry->function->GetParmsSize());
    }
    return entry;
}

std::shared_ptr<ResolvedFunction> lookup(UObject* self, const wchar_t* function_name)
{
    UStruct* owner = function_owner(self);
    if (!owner)
    {
        return resolve(self, owner, function_name);
    }
    auto it = g_cache.find(CacheKeyView{owner, function_name});
    if (it == g_cache.end())
    {
        it = g_cache.emplace(CacheKey{owner, function_name}, nullptr).first;
    }
    else if (still_valid(*it->second, owner))
    {
        return it->second;
    }
    it->second = resolve(self, owner, function_name);
    return it->second;
}

ResolvedFunction::ParamSlot find_param(UFunction* function, std::string_view name)
{
    ResolvedFunction::ParamSlot slot;
    const std::wstring wide = widen(name);
    FProperty* prop = function->FindProperty(FName(wide.c_str(), FNAME_Find));
    if (prop && prop->HasAnyPropertyFlags(CPF_Parm))
    {
        slot.offset = prop->GetOffset_Internal();
        slot.size = prop->GetSize();
    }
    return slot;
}

} // namespace

FunctionCall::FunctionCall(UObject* self, const wchar_t* function_name) : m_self(self)
{
    if (!self)
    {
        return;
    }
    m_resolved = lookup(self, function_name);
    m_function = m_resolved->function;
    if (m_function)
    {
        m_parms_size = m_resolved->parms_size;
        if (m_parms_size > k_inline_parms)
        {
            m_heap = std::make_unique<std::uint8_t[]>(m_parms_size);
        }
        else
        {
            std::memset(m_inline.data(), 0, m_parms_size);
        }
    }
}

FunctionCall::FunctionCall(FunctionCall&& other) noexcept
{
    *this = std::move(other);
}

FunctionCall& FunctionCall::operator=(FunctionCall&& other) noexcept
{
    if (this != &other)
    {
        m_self = other.m_self;
        m_resolved = std::move(other.m_resolved);
        m_function = std::exchange(other.m_function, nullptr);
        m_parms_size = std::exchange(other.m_parms_size, 0);
        m_heap = std::move(other.m_heap);
        if (!m_heap)
        {
            std::memcpy(m_inline.data(), other.m_inline.data(), m_parms_size);
        }
        m_strings = std::move(other.m_strings);
    }
    return *this;
}

void FunctionCall::clear_cache()
{
    g_cache.clear();
}

void* FunctionCall::slot(std::string_view param, std::size_t size) const
{
    if (!m_function)
    {
        return nullptr;
    }
    auto& params = m_resolved->params;
    auto it = params.find(param);
    if (it == params.end())
    {
        it = params.emplace(std::string(param), find_param(m_function, param)).first;
    }
    const ResolvedFunction::ParamSlot& found = it->second;
    if (found.offset < 0 || static_cast<std::size_t>(found.size) != size ||
        static_cast<std::size_t>(found.offset) + size > m_parms_size)
    {
        return nullptr;
    }
    return parms() + found.offset;
}

bool FunctionCall::set_string(std::string_view param, std::wstring_view text)
{
    struct StringLayout
    {
        const wchar_t* data;
        std::int32_t num; // characters including the terminator
        std::int32_t max;
    };
    static_assert(sizeof(StringLayout) == 0x10);
    void* p = slot(param, sizeof(StringLayout));
    if (!p)
    {
        return false;
    }
    auto it = m_strings.find(param);
    if (it == m_strings.end())
    {
        it = m_strings.emplace(std::string(param), std::wstring()).first;
    }
    it->second.assign(text.begin(), text.end());
    const auto num = static_cast<std::int32_t>(it->second.size() + 1);
    const StringLayout value{it->second.c_str(), num, num};
    std::memcpy(p, &value, sizeof(value));
    return true;
}

bool FunctionCall::invoke()
{
    if (!m_function || !m_self || m_self->IsUnreachable())
    {
        return false;
    }
    m_self->ProcessEvent(m_function, m_parms_size == 0 ? nullptr : parms());
    return true;
}

} // namespace gsscoop::game
