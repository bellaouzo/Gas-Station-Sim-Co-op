#pragma once
// Property values as Unreal's export text (the format of the console "set" command), as UTF-8.
// Game thread only.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UFunction;
class FProperty;
struct FFrame;
} // namespace RC::Unreal

namespace gsscoop::game
{

std::string export_text(RC::Unreal::FProperty* prop, const void* value, RC::Unreal::UObject* parent);
// false if the text doesn't parse as the property's type; the value may be partly written then
bool import_text(RC::Unreal::FProperty* prop, void* value, std::string_view text, RC::Unreal::UObject* owner);

// A property of the object's class by name, or null.
RC::Unreal::FProperty* find_property(RC::Unreal::UObject* obj, std::string_view name);

// The function's parameters in declaration order, the return value left out.
std::vector<RC::Unreal::FProperty*> function_params(RC::Unreal::UFunction* function);
// Where a parameter's value is during a hook: by-ref arguments of a Blueprint function live in its frame.
void* param_value(RC::Unreal::FProperty* param, std::uint8_t* locals, RC::Unreal::FFrame* frame);

// A parameter block for ProcessEvent with every parameter constructed, and destroyed again with it.
class ParmsBlock
{
  public:
    explicit ParmsBlock(RC::Unreal::UFunction* function);
    ~ParmsBlock();
    ParmsBlock(const ParmsBlock&) = delete;
    ParmsBlock& operator=(const ParmsBlock&) = delete;

    std::uint8_t* data() { return m_size ? m_data.get() : nullptr; }

  private:
    RC::Unreal::UFunction* m_function;
    std::size_t m_size{};
    std::unique_ptr<std::uint8_t[]> m_data;
};

} // namespace gsscoop::game
