#include "ActorPose.h"

#include "game/engine/ActorRead.h"
#include "game/engine/Prop.h"

#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

const Prop<UObject*> k_root_component{STR("RootComponent"), Miss::Quiet};
// USceneComponent
const Prop<UObject*> k_attach_parent{STR("AttachParent"), Miss::Quiet};
const Prop<core::Vec3> k_relative_location{STR("RelativeLocation"), Miss::Quiet};
const Prop<core::Rot3> k_relative_rotation{STR("RelativeRotation"), Miss::Quiet};

// The root's fields when they are its world pose, else null.
bool root_pose(UObject* actor, const core::Vec3*& pos, const core::Rot3*& rot)
{
    UObject* root = k_root_component.object(actor);
    UObject** parent = k_attach_parent.ptr(root);
    if (!parent || *parent)
    {
        return false;
    }
    pos = k_relative_location.ptr(root);
    rot = k_relative_rotation.ptr(root);
    return pos && rot;
}

} // namespace

void quick_pose(UObject* actor, core::Vec3& pos, core::Rot3& rot)
{
    const core::Vec3* root_pos = nullptr;
    const core::Rot3* root_rot = nullptr;
    if (root_pose(actor, root_pos, root_rot))
    {
        pos = *root_pos;
        rot = *root_rot;
        return;
    }
    read_pose(actor, pos, rot);
}

core::Vec3 quick_location(UObject* actor)
{
    const core::Vec3* root_pos = nullptr;
    const core::Rot3* root_rot = nullptr;
    return root_pose(actor, root_pos, root_rot) ? *root_pos : actor_location(actor);
}

} // namespace gsscoop::game
