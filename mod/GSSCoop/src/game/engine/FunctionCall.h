#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UFunction;
} // namespace RC::Unreal

namespace gsscoop::game
{

struct ResolvedFunction;

// Calls a UFunction through ProcessEvent. The parameter block is zeroed and never constructed or
// destroyed, so only plain-data parameters work: numbers, bools, enums, object pointers, and FString
// inputs through set_string. Out FStrings and return FStrings are allocated by the engine and leak.
// Lookups are cached per class and function name, game thread only.
class FunctionCall
{
  public:
    FunctionCall(RC::Unreal::UObject* self, const wchar_t* function_name);
    FunctionCall(const FunctionCall&) = delete;
    FunctionCall& operator=(const FunctionCall&) = delete;
    FunctionCall(FunctionCall&&) = default;
    FunctionCall& operator=(FunctionCall&&) = default;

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

    // The FString points at a buffer this object owns. Natives copy their string inputs, and since the
    // block is never destroyed the engine never frees it, so the buffer only has to outlive invoke().
    bool set_string(std::string_view param, std::wstring_view text);

    bool invoke();

    // Called before a map loads, when most Blueprint classes are about to go away.
    static void clear_cache();

  private:
    void* slot(std::string_view param, std::size_t size) const;

    RC::Unreal::UObject* m_self;
    std::shared_ptr<ResolvedFunction> m_resolved;
    RC::Unreal::UFunction* m_function{};
    mutable std::vector<std::uint8_t> m_parms;
    std::map<std::string, std::wstring, std::less<>> m_strings;  // map nodes keep the buffers in place
};

} // namespace gsscoop::game
