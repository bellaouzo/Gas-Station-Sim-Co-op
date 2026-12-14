#pragma once
// Engine containers read and written in place, laid out as in UE 4.27.
#include <cstdint>
#include <cstring>
#include <string>
#include <Unreal/NameTypes.hpp>

namespace gsscoop::game
{

struct RawArray
{
    std::uint8_t* data;
    std::int32_t num;
    std::int32_t max;
};

// FGameplayTagContainer: TArray<FGameplayTag> GameplayTags, then the engine's cached ParentTags. An
// FGameplayTag is one FName.
struct RawTagContainer
{
    RawArray tags;
    RawArray parents;
};
static_assert(sizeof(RawTagContainer) == 0x20);

// FTransform: FQuat, then FVector translation and scale, each padded to 16 bytes. Identity by default.
struct alignas(16) RawTransform
{
    float rotation[4]{0.f, 0.f, 0.f, 1.f};
    float translation[3]{};
    float pad0{};
    float scale[3]{1.f, 1.f, 1.f};
    float pad1{};
};
static_assert(sizeof(RawTransform) == 0x30);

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
