#pragma once
// Which of a tool's body animations a puppet can play. Unreal 4.27 only plays an animation on the exact
// skeleton it was made for, and puppets come with the older NPC body or the newer male or female one.
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

// A sequence looped in the slot of the game's own montage for the same skeleton.
struct BodyAnim
{
    std::string_view anim;
    std::string_view montage;
};

// Goes through the animations in order, one load at a time, until one is made for the skeleton.
class BodyAnimPick
{
  public:
    BodyAnimPick() = default;
    BodyAnimPick(std::span<const BodyAnim> anims, std::string skeleton);

    const std::string& skeleton() const { return m_skeleton; }
    // The animation to load and check next, or null once one fits or all are checked.
    const BodyAnim* next() const;
    // next()'s skeleton once loaded, empty if it didn't load.
    void checked(std::string_view anim_skeleton);
    const BodyAnim* chosen() const;
    bool none_fit() const { return !chosen() && !next(); }
    // Why none fit, naming each animation's skeleton.
    std::string why_none() const;

  private:
    std::span<const BodyAnim> m_anims;
    std::string m_skeleton;
    std::vector<std::string> m_seen; // skeleton of each animation checked so far
    int m_chosen{-1};
};

// The object name after the last '.' or '/' of a path.
std::string_view short_asset_name(std::string_view path);

} // namespace gsscoop::core
