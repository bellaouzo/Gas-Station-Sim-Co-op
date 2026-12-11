#include "Prop.h"

#include "Log.h"

#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/UScriptStruct.hpp>
#include <utility>

namespace gsscoop::game
{

using namespace RC::Unreal;

namespace
{

// Where GetValuePtrByPropertyNameInChain looks: the object itself when it is a struct, else its class.
UStruct* owner_of(UObject* obj)
{
    UClass* cls = obj->GetClassPrivate();
    if (cls && cls->HasAllCastFlags(static_cast<EClassCastFlags>(UStruct::StaticClassCastFlags())))
    {
        return static_cast<UStruct*>(obj);
    }
    return cls;
}

FProperty* find_in_chain(UStruct* owner, const wchar_t* name)
{
    const FName fname(name, FNAME_Find);
    if (!owner || fname.IsNone())
    {
        return nullptr;
    }
    // Equals ignores the name's number, so a Blueprint variable reusing a native name (Amount_0 on
    // Side_Notification_WBP_C, a subclass field and so found first) matched too. An exact match wins.
    FProperty* loose = nullptr;
    for (FProperty* prop :
         TFieldRange<FProperty>(owner, EFieldIterationFlags::IncludeSuper | EFieldIterationFlags::IncludeDeprecated))
    {
        if (prop->GetFName().IsEqual(fname))
        {
            return prop;
        }
        if (!loose && prop->GetFName().Equals(fname))
        {
            loose = prop;
        }
    }
    return loose;
}

std::string short_name(UStruct* owner)
{
    return owner ? narrow(owner->GetName()) : std::string("?");
}

} // namespace

PropBase::PropBase(const wchar_t* name, std::size_t size, std::initializer_list<EntryField> fields, bool optional)
    : m_name(name), m_size(size), m_fields(fields), m_optional(optional)
{
}

std::string PropBase::size_problem(UStruct* owner, FProperty* prop) const
{
    const auto found = prop ? std::optional<std::size_t>(static_cast<std::size_t>(prop->GetSize())) : std::nullopt;
    return core::size_problem(short_name(owner), narrow(m_name), m_size, found);
}

std::string PropBase::fields_problem(UStruct* owner, FProperty* value) const
{
    if (m_fields.empty())
    {
        return {};
    }
    UStruct* entry =
        value && value->IsA<FStructProperty>() ? static_cast<FStructProperty*>(value)->GetStruct().Get() : nullptr;
    if (!entry)
    {
        return std::format("{}.{} is not the struct expected", short_name(owner), narrow(m_name));
    }
    for (const EntryField& f : m_fields)
    {
        FProperty* field = find_in_chain(entry, f.name);
        const auto found = field ? std::optional<core::FieldLayout>(
                                       core::FieldLayout{static_cast<std::size_t>(field->GetOffset_Internal()),
                                                         static_cast<std::size_t>(field->GetSize())})
                                 : std::nullopt;
        if (std::string why = core::field_problem(short_name(entry), narrow(f.name), {f.offset, f.size}, found);
            !why.empty())
        {
            return why;
        }
    }
    return {};
}

std::string PropBase::problem(UStruct* owner, FProperty* prop) const
{
    if (std::string why = size_problem(owner, prop); !why.empty())
    {
        return why;
    }
    return fields_problem(owner, prop);
}

const PropBase::Slot* PropBase::slot(UObject* obj) const
{
    if (!obj)
    {
        return nullptr;
    }
    UStruct* owner = owner_of(obj);
    if (!owner)
    {
        return nullptr;
    }
    // The weak pointer catches a streamed-out Blueprint class whose address a new class now uses.
    Slot* found = nullptr;
    for (Slot& s : m_slots)
    {
        if (s.owner == owner)
        {
            if (s.weak.Get() == owner)
            {
                return &s;
            }
            found = &s;
            break;
        }
    }
    if (!found)
    {
        found = &m_slots.emplace_back();
    }
    FProperty* prop = find_in_chain(owner, m_name);
    const std::string why = problem(owner, prop);
    *found = Slot{owner, FWeakObjectPtr(owner), why.empty() ? prop : nullptr};
    if (!why.empty() && !m_optional && !std::exchange(m_logged, true))
    {
        log_warn("layout", why + "; reads of it are skipped");
    }
    return found;
}

FProperty* PropBase::property(UObject* obj) const
{
    const Slot* s = slot(obj);
    return s ? s->prop : nullptr;
}

void* PropBase::address(UObject* obj) const
{
    FProperty* prop = property(obj);
    return prop ? prop->ContainerPtrToValuePtr<void>(obj) : nullptr;
}

std::optional<bool> PropBase::read_bool(UObject* obj) const
{
    FProperty* prop = property(obj);
    if (!prop)
    {
        return std::nullopt;
    }
    if (prop->IsA<FBoolProperty>())
    {
        return static_cast<FBoolProperty*>(prop)->GetPropertyValueInContainer(obj);
    }
    return *prop->ContainerPtrToValuePtr<bool>(obj);
}

bool PropBase::write_bool(UObject* obj, bool value) const
{
    FProperty* prop = property(obj);
    if (!prop)
    {
        return false;
    }
    if (prop->IsA<FBoolProperty>())
    {
        static_cast<FBoolProperty*>(prop)->SetPropertyValueInContainer(obj, value);
    }
    else
    {
        *prop->ContainerPtrToValuePtr<bool>(obj) = value;
    }
    return true;
}

UObject* PropBase::live_value(const void* slot)
{
    UObject* value = slot ? *static_cast<UObject* const*>(slot) : nullptr;
    return value && !value->IsUnreachable() ? value : nullptr;
}

void PropBase::report(UStruct* owner, core::LayoutReport& out) const
{
    out.add(problem(owner, find_in_chain(owner, m_name)));
}

ArrayLayout::ArrayLayout(const wchar_t* name, std::size_t stride, std::initializer_list<EntryField> fields)
    : PropBase(name, sizeof(RawArray), fields), m_stride(stride)
{
}

std::string ArrayLayout::problem(UStruct* owner, FProperty* prop) const
{
    if (std::string why = size_problem(owner, prop); !why.empty())
    {
        return why;
    }
    const std::string owner_name = short_name(owner);
    const std::string name = narrow(this->name());
    if (!prop->IsA<FArrayProperty>())
    {
        return std::format("{}.{} is not an array", owner_name, name);
    }
    FProperty* inner = static_cast<FArrayProperty*>(prop)->GetInner();
    const std::size_t inner_size = inner ? static_cast<std::size_t>(inner->GetElementSize()) : 0;
    if (std::string why = core::stride_problem(owner_name, name, m_stride, inner_size); !why.empty())
    {
        return why;
    }
    return fields_problem(owner, inner);
}

bool check_layout(std::string_view system, const LayoutTable& table)
{
    core::LayoutReport report(table.feature);
    for (const LayoutTable::Group& group : table.groups)
    {
        auto* cls = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, group.class_path);
        if (!cls)
        {
            if (std::wstring_view(group.class_path).starts_with(L"/Script/"))
            {
                report.add(std::format("class {} is gone", narrow(group.class_path)));
            }
            continue;
        }
        for (const PropBase* prop : group.props)
        {
            prop->report(cls, report);
        }
    }
    if (!report.ok())
    {
        log_error(system, report.line());
    }
    return report.ok();
}

} // namespace gsscoop::game
