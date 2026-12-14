#pragma once
// Plays gestures on other players' puppets (core/sync/Gestures.h): once for what a player just did, and
// in a loop while they stand at a register or pump. Each body gets the animation made for its skeleton.
// Game thread only.
#include "core/protocol/PlayerMessages.h"
#include "core/sync/BodyAnimPick.h"
#include "core/Types.h"

#include <map>
#include <optional>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <utility>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class PuppetManager;

class PuppetGestures
{
  public:
    explicit PuppetGestures(const PuppetManager& puppets) : m_puppets(puppets) {}

    void play(core::PlayerId id, core::Gesture gesture, double now);
    // The loop the player's puppet should hold now; nullopt for none.
    void hold(core::PlayerId id, std::optional<core::Gesture> loop);
    void update(RC::Unreal::UWorld* world, double now);
    void forget(core::PlayerId id);
    void clear();

  private:
    struct Body
    {
        std::optional<core::Gesture> pending;
        double pending_until{};
        std::optional<core::Gesture> loop;
        std::optional<core::Gesture> playing;
        RC::Unreal::FWeakObjectPtr instance;
        RC::Unreal::FWeakObjectPtr montage;
        double next_loop_try{};
    };
    struct Choice
    {
        core::BodyAnimPick pick;
        bool told{}; // the outcome is logged
    };

    // A gesture that can't start this soon (its animation still loading) is dropped.
    static constexpr double k_late = 2.0;
    // A loop the body dropped is started again at most this often.
    static constexpr double k_loop_retry = 1.0;

    void update_body(RC::Unreal::UWorld* world, core::PlayerId id, Body& body, double now);
    // The animation for gesture on this skeleton, null while it loads or when none fits.
    const core::BodyAnim* choose(RC::Unreal::UWorld* world, core::PlayerId id, core::Gesture gesture,
                                 const std::string& skeleton, double now, bool& waiting);
    void start(core::PlayerId id, Body& body, RC::Unreal::UObject* instance, core::Gesture gesture,
               const core::BodyAnim& anim, const std::string& skeleton);
    static void stop(Body& body);

    const PuppetManager& m_puppets;
    std::map<core::PlayerId, Body> m_bodies;
    std::map<std::pair<std::string, core::Gesture>, Choice> m_choices; // by skeleton
    std::map<std::pair<std::string, core::Gesture>, bool> m_started_once;
};

} // namespace gsscoop::game
