#include "ActorRead.h"

#include "Log.h"

#include <cstdint>
#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{

using namespace RC::Unreal;

core::EntityHandle handle_of(UObject* obj)
{
    return obj ? reinterpret_cast<std::uintptr_t>(obj) : 0;
}

std::string class_path(UObject* obj)
{
    auto* cls = obj->GetClassPrivate();
    return cls ? narrow(cls->GetPathName()) : std::string{};
}

bool live_actor(UObject* obj)
{
    return obj && !obj->IsUnreachable() && !obj->HasAnyFlags(RF_ClassDefaultObject) && obj->IsA<AActor>();
}

bool is_a(UObject* obj, const wchar_t* class_name)
{
    for (UClass* cls = obj ? obj->GetClassPrivate() : nullptr; cls; cls = cls->GetSuperClass())
    {
        if (cls->GetName() == class_name)
        {
            return true;
        }
    }
    return false;
}

UObject* actor_field(UObject* obj, const wchar_t* name)
{
    auto** p = obj->GetValuePtrByPropertyNameInChain<UObject*>(name);
    return p && live_actor(*p) ? *p : nullptr;
}

bool actor_hidden(UObject* actor)
{
    static FBoolProperty* hidden = nullptr;
    if (!hidden)
    {
        hidden = static_cast<FBoolProperty*>(actor->GetPropertyByNameInChain(STR("bHidden")));
    }
    return hidden && hidden->GetPropertyValueInContainer(actor);
}

std::optional<bool> read_bool_property(UObject* obj, const wchar_t* name)
{
    auto* prop = obj ? obj->GetPropertyByNameInChain(name) : nullptr;
    if (!prop || !prop->IsA<FBoolProperty>())
    {
        return std::nullopt;
    }
    return static_cast<FBoolProperty*>(prop)->GetPropertyValueInContainer(obj);
}

bool write_bool_property(UObject* obj, const wchar_t* name, bool value)
{
    auto* prop = obj ? obj->GetPropertyByNameInChain(name) : nullptr;
    if (!prop || !prop->IsA<FBoolProperty>())
    {
        return false;
    }
    static_cast<FBoolProperty*>(prop)->SetPropertyValueInContainer(obj, value);
    return true;
}

core::Vec3 actor_location(UObject* actor)
{
    const auto l = static_cast<AActor*>(actor)->K2_GetActorLocation();
    return {static_cast<float>(l.X()), static_cast<float>(l.Y()), static_cast<float>(l.Z())};
}

void read_pose(UObject* actor, core::Vec3& pos, core::Rot3& rot)
{
    const auto r = static_cast<AActor*>(actor)->K2_GetActorRotation();
    pos = actor_location(actor);
    rot = {static_cast<float>(r.GetPitch()), static_cast<float>(r.GetYaw()), static_cast<float>(r.GetRoll())};
}

} // namespace gsscoop::game
