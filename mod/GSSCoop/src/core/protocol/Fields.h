#pragma once
// Writes and reads any struct that lists its wire fields, in wire order, as k_fields (a tuple of member
// pointers). read also checks the struct's bool valid() const, if it has one, after its fields.
#include "core/Bytes.h"
#include "core/Types.h"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace gsscoop::core
{

template <class T>
concept HasFields = requires { T::k_fields; };

// A struct that writes its own bytes, for a layout the field list can't describe.
template <class T>
concept SelfPacked = requires(const T& c, T& v, ByteWriter& w, ByteReader& r) {
    c.pack(w);
    { v.unpack(r) } -> std::convertible_to<bool>;
};

namespace fields
{

template <class T> inline constexpr bool k_is_vector = false;
template <class T> inline constexpr bool k_is_vector<std::vector<T>> = true;
template <class T> inline constexpr bool k_is_long_list = false;
template <class T> inline constexpr bool k_is_long_list<LongList<T>> = true;
template <class> inline constexpr bool k_no_encoding = false;

template <class T> bool is_valid(const T& v)
{
    if constexpr (requires {
                      { v.valid() } -> std::convertible_to<bool>;
                  })
    {
        return v.valid();
    }
    else
    {
        return true;
    }
}

template <class T> void write_value(ByteWriter& w, const T& v)
{
    if constexpr (SelfPacked<T>)
    {
        v.pack(w);
    }
    else if constexpr (HasFields<T>)
    {
        std::apply([&](auto... field) { (write_value(w, v.*field), ...); }, T::k_fields);
    }
    else if constexpr (std::is_enum_v<T>)
    {
        write_value(w, static_cast<std::underlying_type_t<T>>(v));
    }
    else if constexpr (std::is_same_v<T, bool>)
    {
        w.u8(v ? 1 : 0);
    }
    else if constexpr (std::is_integral_v<T>)
    {
        static_assert(sizeof(T) <= 4, "the wire has no 64-bit integers");
        const auto u = static_cast<std::make_unsigned_t<T>>(v);
        if constexpr (sizeof(T) == 1)
        {
            w.u8(u);
        }
        else if constexpr (sizeof(T) == 2)
        {
            w.u16(u);
        }
        else
        {
            w.u32(u);
        }
    }
    else if constexpr (std::is_same_v<T, float>)
    {
        w.f32(v);
    }
    else if constexpr (std::is_same_v<T, double>)
    {
        w.f64(v);
    }
    else if constexpr (std::is_same_v<T, std::string>)
    {
        w.str(v);
    }
    else if constexpr (std::is_same_v<T, Vec3>)
    {
        w.vec3(v);
    }
    else if constexpr (std::is_same_v<T, Rot3>)
    {
        w.rot3(v);
    }
    else if constexpr (std::is_same_v<T, Bytes>)
    {
        w.blob(v);
    }
    else if constexpr (k_is_vector<T>)
    {
        const auto count = w.count8(v.size());
        for (std::size_t i = 0; i < count; ++i)
        {
            write_value(w, v[i]);
        }
    }
    else if constexpr (k_is_long_list<T>)
    {
        const auto count = w.count16(v.size());
        for (std::size_t i = 0; i < count; ++i)
        {
            write_value(w, v[i]);
        }
    }
    else
    {
        static_assert(k_no_encoding<T>, "no wire encoding for this field type");
    }
}

template <class T> void read_plain(ByteReader& r, T& v)
{
    if constexpr (std::is_enum_v<T>)
    {
        std::underlying_type_t<T> raw{};
        read_plain(r, raw);
        v = static_cast<T>(raw);
    }
    else if constexpr (std::is_integral_v<T>)
    {
        static_assert(sizeof(T) <= 4, "the wire has no 64-bit integers");
        if constexpr (sizeof(T) == 1)
        {
            v = static_cast<T>(r.u8());
        }
        else if constexpr (sizeof(T) == 2)
        {
            v = static_cast<T>(r.u16());
        }
        else
        {
            v = static_cast<T>(r.u32());
        }
    }
    else if constexpr (std::is_same_v<T, float>)
    {
        v = r.f32();
    }
    else if constexpr (std::is_same_v<T, double>)
    {
        v = r.f64();
    }
    else if constexpr (std::is_same_v<T, std::string>)
    {
        v = r.str();
    }
    else if constexpr (std::is_same_v<T, Vec3>)
    {
        v = r.vec3();
    }
    else if constexpr (std::is_same_v<T, Rot3>)
    {
        v = r.rot3();
    }
    else if constexpr (std::is_same_v<T, Bytes>)
    {
        v = r.blob();
    }
    else
    {
        static_assert(k_no_encoding<T>, "no wire encoding for this field type");
    }
}

// False for a bad bool, an invalid nested struct or list entry, or a failed valid(). Truncation only
// clears r.ok(), which decode() checks.
template <class T> bool read_value(ByteReader& r, T& v)
{
    if constexpr (SelfPacked<T>)
    {
        return v.unpack(r) && is_valid(v);
    }
    else if constexpr (HasFields<T>)
    {
        const bool ok = std::apply([&](auto... field) { return (read_value(r, v.*field) && ...); }, T::k_fields);
        return ok && is_valid(v);
    }
    else if constexpr (std::is_same_v<T, bool>)
    {
        const std::uint8_t raw = r.u8();
        v = raw != 0;
        return raw <= 1;
    }
    else if constexpr ((k_is_vector<T> && !std::is_same_v<T, Bytes>) || k_is_long_list<T>)
    {
        v.clear();
        const std::uint16_t count = k_is_long_list<T> ? r.u16() : r.u8();
        for (std::uint16_t i = 0; i < count && r.ok(); ++i)
        {
            typename T::value_type item{};
            if (!read_value(r, item))
            {
                return false;
            }
            v.push_back(std::move(item));
        }
        return true;
    }
    else
    {
        read_plain(r, v);
        return true;
    }
}

} // namespace fields

template <HasFields M> void write(ByteWriter& w, const M& m)
{
    fields::write_value(w, m);
}

template <HasFields M> bool read(ByteReader& r, M& m)
{
    return fields::read_value(r, m);
}

} // namespace gsscoop::core
