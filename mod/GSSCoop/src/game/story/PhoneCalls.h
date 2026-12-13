#pragma once
// The uncle's calls at the phone booth (UPhoneCallObjective). The game shows a call only to the player who
// answers it: WBP_PhoneNotification_C with the call's text and its CallCue voice. This reads the calls this
// machine's game showed and shows another player's call the same way, closes a call another player closed,
// and starts or stops the booth's ring. Game thread only.
#include "core/protocol/StoryMessages.h"
#include "game/engine/CachedObject.h"
#include "game/engine/ReplicaSpawn.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class PhoneCalls
{
  public:
    struct Call
    {
        std::uint8_t type{};
        bool shelf_anim{};
    };

    // A call widget was constructed. The ones play() makes are left out.
    void shown(RC::Unreal::UObject* widget, double now);
    // The calls this machine's game showed, once their widgets have their call type.
    std::vector<Call> take_answered(double now);
    // Another player's call: the booth stops ringing, the call's widget opens and its voice plays.
    bool play(const Call& call, double now);
    // The player closed a call widget (WBP_PhoneNotification_C:AtEscClick): its call type. Nothing for the
    // ones close() closes.
    std::optional<std::uint8_t> closed_by_player(RC::Unreal::UObject* widget) const;
    // Another player closed this call: closes this machine's open widgets of it as the game would. How many.
    std::size_t close(std::uint8_t type);

    // Whether the booth's ring sound plays now; nullopt without a booth.
    std::optional<bool> booth_playing(double now);
    bool start_ringing(double now);
    bool stop_ringing(double now);

    void reset();
    std::size_t played() const { return m_played; }

  private:
    struct Seen
    {
        RC::Unreal::FWeakObjectPtr widget;
        double at{};
    };

    RC::Unreal::UObject* show_widget(const Call& call);
    bool play_voice(std::uint8_t type);
    std::string voice_path(std::uint8_t type);
    bool booth_call(const wchar_t* function, double now);

    std::vector<Seen> m_seen;
    ReplicaSpawner m_classes; // loads the widget class
    SingletonCache m_singletons;
    bool m_showing{};
    bool m_closing{};
    bool m_logged_widget{};
    bool m_logged_voice{};
    std::size_t m_played{};
};

} // namespace gsscoop::game
