#include "ParamText.h"

#include "TraceText.h"

#include <Unreal/Core/Containers/FString.hpp>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/FFrame.hpp>
#include <Unreal/UFunction.hpp>

namespace gsstracer
{
namespace
{

using namespace RC::Unreal;

void* value_address(FProperty* prop, std::uint8_t* parms, FFrame* script_frame)
{
    // Blueprint frames keep a by-ref argument's real address in OutParms, not in Locals.
    if (script_frame && prop->HasAnyPropertyFlags(CPF_ReferenceParm))
    {
        if (void* addr = FindOutParamValueAddress(*script_frame, prop))
        {
            return addr;
        }
    }
    return prop->ContainerPtrToValuePtr<void>(parms);
}

std::string value_text(FProperty* prop, void* value, std::size_t max_chars)
{
    FString text;
    // Passing the value as its own default makes structs export every field.
    prop->ExportTextItem(text, value, value, nullptr, 0);
    return clip(narrow(*text), max_chars);
}

} // namespace

std::string param_text(UFunction* function, std::uint8_t* parms, FFrame* script_frame, std::size_t max_value_chars)
{
    if (!function || !parms)
    {
        return "(?)";
    }
    std::string out = "(";
    bool first = true;
    for (FProperty* prop : TFieldRange<FProperty>(function, EFieldIterationFlags::IncludeDeprecated))
    {
        if (!prop->HasAnyPropertyFlags(CPF_Parm) || prop->HasAnyPropertyFlags(CPF_ReturnParm))
        {
            continue;
        }
        // Pure outputs hold nothing yet when the call starts.
        if (prop->HasAnyPropertyFlags(CPF_OutParm) && !prop->HasAnyPropertyFlags(CPF_ReferenceParm))
        {
            continue;
        }
        if (!first)
        {
            out += ", ";
        }
        first = false;
        out +=
            narrow(prop->GetName()) + "=" + value_text(prop, value_address(prop, parms, script_frame), max_value_chars);
    }
    return out + ")";
}

} // namespace gsstracer
