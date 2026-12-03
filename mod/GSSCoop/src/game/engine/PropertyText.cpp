#include "PropertyText.h"

#include "common/Platform.h"

#include <Unreal/Core/Containers/FString.hpp>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/FFrame.hpp>
#include <Unreal/FOutputDevice.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UFunction.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{

using namespace RC::Unreal;

std::string export_text(FProperty* prop, const void* value, UObject* parent)
{
    FString text;
    // Passing the value as its own default makes structs export every field.
    prop->ExportTextItem(text, value, value, parent, 0);
    return platform::wide_to_utf8(std::wstring_view(*text, static_cast<std::size_t>(text.Len())));
}

bool import_text(FProperty* prop, void* value, std::string_view text, UObject* owner)
{
    const std::wstring wide = platform::utf8_to_wide(text);
    // The engine reports parse problems to this device; a null one crashes on the first warning.
    FOutputDevice errors{};
    return prop->ImportText(wide.c_str(), value, 0, owner, &errors) != nullptr;
}

FProperty* find_property(UObject* obj, std::string_view name)
{
    if (!obj)
    {
        return nullptr;
    }
    const std::wstring wide = platform::utf8_to_wide(name);
    return obj->GetClassPrivate()->FindProperty(FName(wide.c_str(), FNAME_Find));
}

std::vector<FProperty*> function_params(UFunction* function)
{
    std::vector<FProperty*> out;
    if (!function)
    {
        return out;
    }
    for (FProperty* prop : TFieldRange<FProperty>(function, EFieldIterationFlags::IncludeDeprecated))
    {
        if (prop->HasAnyPropertyFlags(CPF_Parm) && !prop->HasAnyPropertyFlags(CPF_ReturnParm))
        {
            out.push_back(prop);
        }
    }
    return out;
}

void* param_value(FProperty* param, std::uint8_t* locals, FFrame* frame)
{
    if (frame && param->HasAnyPropertyFlags(CPF_ReferenceParm))
    {
        if (void* addr = FindOutParamValueAddress(*frame, param))
        {
            return addr;
        }
    }
    return locals ? param->ContainerPtrToValuePtr<void>(locals) : nullptr;
}

ParmsBlock::ParmsBlock(UFunction* function) : m_function(function)
{
    if (!function)
    {
        return;
    }
    m_size = static_cast<std::size_t>(function->GetParmsSize());
    m_data = std::make_unique<std::uint8_t[]>(m_size ? m_size : 1);
    for (FProperty* prop : TFieldRange<FProperty>(function, EFieldIterationFlags::IncludeDeprecated))
    {
        if (prop->HasAnyPropertyFlags(CPF_Parm))
        {
            prop->InitializeValue_InContainer(m_data.get());
        }
    }
}

ParmsBlock::~ParmsBlock()
{
    if (!m_function || !m_data)
    {
        return;
    }
    for (FProperty* prop : TFieldRange<FProperty>(m_function, EFieldIterationFlags::IncludeDeprecated))
    {
        if (prop->HasAnyPropertyFlags(CPF_Parm))
        {
            prop->DestroyValue_InContainer(m_data.get());
        }
    }
}

} // namespace gsscoop::game
