#include "ToolHand.h"

#include "core/sync/ToolHold.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"

#include <format>
#include <string>
#include <Unreal/UObject.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// Sockets made for things held in the right hand, tried before the bones.
constexpr const wchar_t* k_sockets[] = {L"RightHandSocket", L"hand_rSocket",  L"Hand_R_Socket",
                                        L"RHandSocket",     L"hand_r_socket", L"Hand_RSocket"};
constexpr std::int32_t k_max_bones = 512;

bool has_socket(UObject* mesh, const FName& name)
{
    FunctionCall call(mesh, STR("DoesSocketExist"));
    return call.set<FName>("InSocketName", name) && call.invoke() && call.get<bool>("ReturnValue").value_or(false);
}

} // namespace

std::optional<core::Vec3> PuppetHands::right_hand(core::PlayerId id, UObject* puppet)
{
    Hand& hand = m_hands[id];
    if (hand.puppet.Get() != puppet)
    {
        hand = find(id, puppet);
    }
    UObject* mesh = hand.mesh.Get();
    if (!hand.found || !mesh)
    {
        return std::nullopt;
    }
    FunctionCall call(mesh, STR("GetSocketLocation"));
    if (!call.set<FName>("InSocketName", hand.bone) || !call.invoke())
    {
        return std::nullopt;
    }
    return call.get<core::Vec3>("ReturnValue");
}

PuppetHands::Hand PuppetHands::find(core::PlayerId id, UObject* puppet)
{
    Hand hand;
    hand.puppet = FWeakObjectPtr(puppet);
    UObject* mesh = field_object(puppet, STR("Mesh"));
    if (!mesh)
    {
        return hand; // the cube
    }
    hand.mesh = FWeakObjectPtr(mesh);
    for (const wchar_t* socket : k_sockets)
    {
        const FName name(socket, FNAME_Add);
        if (has_socket(mesh, name))
        {
            hand.bone = name;
            hand.found = true;
            log_info("items", std::format("player {}'s tools go in socket '{}'", id, narrow(socket)));
            return hand;
        }
    }
    FunctionCall count(mesh, STR("GetNumBones"));
    const std::int32_t bones = count.invoke() ? count.get<std::int32_t>("ReturnValue").value_or(0) : 0;
    std::vector<FName> names;
    std::vector<std::string> texts;
    for (std::int32_t i = 0; i < bones && i < k_max_bones; ++i)
    {
        FunctionCall bone(mesh, STR("GetBoneName"));
        if (bone.set<std::int32_t>("BoneIndex", i) && bone.invoke())
        {
            names.push_back(bone.get<FName>("ReturnValue").value_or(FName()));
            texts.push_back(narrow(names.back().ToString()));
        }
    }
    const int pick = core::pick_hand_bone(texts);
    if (pick < 0)
    {
        log_warn("items", std::format("no right hand among the {} bones of player {}'s puppet; tools show at its side",
                                      texts.size(), id));
        return hand;
    }
    hand.bone = names[static_cast<std::size_t>(pick)];
    hand.found = true;
    log_info("items", std::format("player {}'s tools go in bone '{}'", id, texts[static_cast<std::size_t>(pick)]));
    return hand;
}

} // namespace gsscoop::game
