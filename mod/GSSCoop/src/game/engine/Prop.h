#pragma once
// Properties read and written in place by name. A Prop finds its property once per class and checks
// its size against the C++ type, so a renamed or resized property is one log line and a null instead
// of a wrong read. Systems list their Props in a LayoutTable and check it when a session starts.
// Game thread only.
#include "core/Layout.h"
#include "RawTypes.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UStruct;
class FProperty;
} // namespace RC::Unreal

namespace gsscoop::game
{

enum class Miss
{
    Quiet,
};

// A field the code reads inside a struct value, or inside each entry of an array of structs.
struct EntryField
{
    const wchar_t* name;
    std::size_t offset;
    std::size_t size;
};

class PropBase
{
  public:
    // fields: checked inside a struct value. optional: a miss is expected (the property is looked for on
    // several kinds of object), so it isn't logged.
    PropBase(const wchar_t* name, std::size_t size, std::initializer_list<EntryField> fields = {},
             bool optional = false);
    virtual ~PropBase() = default;
    PropBase(const PropBase&) = delete;
    PropBase& operator=(const PropBase&) = delete;

    const wchar_t* name() const { return m_name; }
    // Where the value lives in obj; null for a null object, or if its class has no such property of this size.
    void* address(RC::Unreal::UObject* obj) const;
    // What doesn't match on this class, into the report.
    void report(RC::Unreal::UStruct* owner, core::LayoutReport& out) const;
    // The property itself on obj's class, for calls that take one (export_text); null as for address.
    RC::Unreal::FProperty* property(RC::Unreal::UObject* obj) const;

  protected:
    // Empty when the property is what the code expects.
    virtual std::string problem(RC::Unreal::UStruct* owner, RC::Unreal::FProperty* prop) const;
    std::string size_problem(RC::Unreal::UStruct* owner, RC::Unreal::FProperty* prop) const;
    std::string fields_problem(RC::Unreal::UStruct* owner, RC::Unreal::FProperty* value) const;
    // FBoolProperty may be a bitfield, so bools go through it
    std::optional<bool> read_bool(RC::Unreal::UObject* obj) const;
    bool write_bool(RC::Unreal::UObject* obj, bool value) const;
    static RC::Unreal::UObject* live_value(const void* slot);

  private:
    struct Slot
    {
        const RC::Unreal::UStruct* owner{};
        RC::Unreal::FWeakObjectPtr weak;
        RC::Unreal::FProperty* prop{}; // null when missing or not as expected
    };

    const Slot* slot(RC::Unreal::UObject* obj) const;

    const wchar_t* m_name;
    std::size_t m_size;
    std::vector<EntryField> m_fields;
    bool m_optional;
    mutable std::vector<Slot> m_slots;
    mutable bool m_logged{};
};

template <class T> class Prop : public PropBase
{
  public:
    explicit Prop(const wchar_t* name, std::initializer_list<EntryField> fields = {})
        : PropBase(name, sizeof(T), fields)
    {
    }
    // A property looked for on objects that may not have it; a miss isn't logged.
    Prop(const wchar_t* name, Miss) : PropBase(name, sizeof(T), {}, true) {}

    T* ptr(RC::Unreal::UObject* obj) const { return static_cast<T*>(address(obj)); }

    std::optional<T> get(RC::Unreal::UObject* obj) const
    {
        if constexpr (std::is_same_v<T, bool>)
        {
            return read_bool(obj);
        }
        else
        {
            const T* p = ptr(obj);
            return p ? std::optional<T>(*p) : std::nullopt;
        }
    }

    bool set(RC::Unreal::UObject* obj, const T& value) const
    {
        if constexpr (std::is_same_v<T, bool>)
        {
            return write_bool(obj, value);
        }
        else
        {
            T* p = ptr(obj);
            if (p)
            {
                *p = value;
            }
            return p != nullptr;
        }
    }

    // An object property's value, if it is still alive.
    RC::Unreal::UObject* object(RC::Unreal::UObject* obj) const
        requires std::is_pointer_v<T>
    {
        return live_value(ptr(obj));
    }
};

struct WideNameHash
{
    using is_transparent = void;
    std::size_t operator()(std::wstring_view text) const { return std::hash<std::wstring_view>{}(text); }
};

// The Prop for a name a shared helper is given by its caller, made on first use and kept for the life of
// the mod. A miss isn't logged; the helper's caller decides what a missing property means.
template <class T> const Prop<T>& prop_named(const wchar_t* name)
{
    static std::unordered_map<std::wstring, std::unique_ptr<Prop<T>>, WideNameHash, std::equal_to<>> props;
    auto it = props.find(std::wstring_view(name));
    if (it == props.end())
    {
        it = props.emplace(std::wstring(name), nullptr).first;
        // The Prop keeps the name's pointer; a map key doesn't move.
        it->second = std::make_unique<Prop<T>>(it->first.c_str(), Miss::Quiet);
    }
    return *it->second;
}

// A TArray read or written at a hand-written stride. The stride is checked against the engine's entry size,
// and each listed field against the entry struct, before any entry is touched.
class ArrayLayout : public PropBase
{
  public:
    ArrayLayout(const wchar_t* name, std::size_t stride, std::initializer_list<EntryField> fields = {});

    RawArray* array(RC::Unreal::UObject* obj) const { return static_cast<RawArray*>(address(obj)); }
    std::size_t stride() const { return m_stride; }
    std::uint8_t* entry(const RawArray& a, std::int32_t i) const
    {
        return a.data + static_cast<std::size_t>(i) * m_stride;
    }

  protected:
    std::string problem(RC::Unreal::UStruct* owner, RC::Unreal::FProperty* prop) const override;

  private:
    std::size_t m_stride;
};

// The properties one feature reads, grouped by the class that declares them.
struct LayoutTable
{
    struct Group
    {
        // A native class ("/Script/GSS2.CashShop") is always loaded, so it can't be missing. A Blueprint
        // class that isn't loaded yet is left to the first read.
        const wchar_t* class_path;
        std::vector<const PropBase*> props;
    };

    const char* feature; // in the log line: "register checkout"
    std::vector<Group> groups;
};

// Checks the table: true if everything matches, else one error line naming the feature and every problem.
// The properties that don't match read null from then on, so the feature can't touch the wrong memory.
bool check_layout(std::string_view system, const LayoutTable& table);

} // namespace gsscoop::game
