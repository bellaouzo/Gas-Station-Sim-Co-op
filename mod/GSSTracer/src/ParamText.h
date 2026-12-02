#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace RC::Unreal
{
class UFunction;
struct FFrame;
} // namespace RC::Unreal

namespace gsstracer
{

// "(Count=-1, Reason=WAITED_TOO_LONG)" for the input parameters of a call that is about to run.
// parms is the function's own parameter block (FFrame::Locals of its frame, or the ProcessEvent parms).
// script_frame is the Blueprint frame, if any; by-ref parameters live behind its OutParms there.
// Returns "(?)" when parms is null.
std::string param_text(RC::Unreal::UFunction* function, std::uint8_t* parms, RC::Unreal::FFrame* script_frame,
                       std::size_t max_value_chars);

} // namespace gsstracer
