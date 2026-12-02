#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string_view>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UFunction;
} // namespace RC::Unreal

namespace gsscoop::game
{

// Calls a UFunction through ProcessEvent. The parameter block is zeroed and never constructed or
// destroyed, so only plain-data parameters work: numbers, bools, enums, object pointers.
class FunctionCall
{
  public:
    FunctionCall(RC::Unreal::UObject* self, const wchar_t* function_name);

    bool valid() const { return m_function != nullptr; }

    template <class T> bool set(std::string_view param, T value)
    {
        void* p = slot(param, sizeof(T));
        if (p)
        {
            std::memcpy(p, &value, sizeof(T));
        }
        return p != nullptr;
    }

    template <class T> std::optional<T> get(std::string_view param) const
    {
        const void* p = slot(param, sizeof(T));
        if (!p)
        {
            return std::nullopt;
        }
        T value;
        std::memcpy(&value, p, sizeof(T));
        return value;
    }

    bool invoke();

  private:
    void* slot(std::string_view param, std::size_t size) const;

    RC::Unreal::UObject* m_self;
    RC::Unreal::UFunction* m_function{};
    mutable std::vector<std::uint8_t> m_parms;
};

} // namespace gsscoop::game
