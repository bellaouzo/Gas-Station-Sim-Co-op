#pragma once
// Engine containers read and written in place, laid out as in UE 4.27.
#include <Unreal/NameTypes.hpp>

#include <cstdint>
#include <cstring>
#include <string>

namespace gsscoop::game
{

struct RawArray
{
    std::uint8_t* data;
    std::int32_t num;
    std::int32_t max;
};

// TSoftClassPtr / TSoftObjectPtr: FWeakObjectPtr, int32 TagAtLastTest, padding, then FSoftObjectPath
// {FName AssetPathName, FString SubPathString}. A null weak pointer makes the engine resolve by path.
struct RawSoftPtr
{
    std::int32_t weak_index;
    std::int32_t weak_serial;
    std::int32_t tag;
    std::int32_t pad;
    std::uint8_t asset_path[8];
    void* sub_path_data;
    std::int32_t sub_path_num;
    std::int32_t sub_path_max;
};
static_assert(sizeof(RawSoftPtr) == 0x28);
static_assert(sizeof(RC::Unreal::FName) == 8);

inline RawSoftPtr soft_ptr(const std::wstring& path)
{
    RawSoftPtr soft{};
    const RC::Unreal::FName name(path.c_str(), RC::Unreal::FNAME_Add);
    std::memcpy(soft.asset_path, &name, sizeof(name));
    return soft;
}

inline std::wstring soft_ptr_path(const RawSoftPtr& soft)
{
    RC::Unreal::FName name;
    std::memcpy(&name, soft.asset_path, sizeof(name));
    return name.ToString();
}

} // namespace gsscoop::game
