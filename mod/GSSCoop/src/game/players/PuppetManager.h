#pragma once
// game thread only. puppets are held weakly so a map change just respawns them.
// A puppet is a character spawned without AI, animated from its speed. Its look is one no NPC uses (PuppetLooks). If
// that class can't be loaded it falls back to a cube.
#include "core/protocol/SessionMessages.h"
#include "core/sync/Interpolator.h"
#include "core/Types.h"
#include "game/customers/replicas/CustomerAnimState.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/players/PuppetCollision.h"
#include "game/players/PuppetLooks.h"
#include "game/players/PuppetSeat.h"
#include "game/players/Riding.h"
#include "game/ui/hud/HudFrame.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class HookRegistry;

class PuppetManager
{
  public:
    // Keeps puppets out of the game's saves.
    void install(HookRegistry& hooks);
    // The fields puppets write; false and one error line if the game's differ.
    static bool check_layout(std::string_view system);

    void add(const core::PlayerInfo& player);
    void remove(core::PlayerId id);
    void push(const core::PlayerTransform& transform, double now);
    // Turns the puppet towards target (a register or a car being fuelled) instead of the player's own yaw.
    void face(core::PlayerId id, std::optional<core::Vec3> target);
    // Stands the puppet at spot (x and y; height stays the player's) instead of where the player is, as at a
    // register, whose minigame leaves the player's body where they clicked from. nullopt lets it go back.
    void stand_at(core::PlayerId id, std::optional<core::Vec3> spot);
    // While the player drives vehicle, hides the puppet in its seat and shows the vehicle's own driver; null
    // stands it up again where the player's transform says.
    void seat(core::PlayerId id, RC::Unreal::UObject* vehicle);
    // While the player rides along on a vehicle someone else drives, carries the puppet on it with its feet at
    // spot (the vehicle's frame); null lets it walk again. A seat in the vehicle comes first.
    void ride(core::PlayerId id, RC::Unreal::UObject* vehicle, const core::Vec3& spot);

    // The character the player chose (core::k_bodies, 0 for the one picked by id) and the colour for its top
    // (0xRRGGBB, none for the model's own). A new character respawns the puppet. Players not added are skipped.
    void set_style(core::PlayerId id, std::uint8_t body, std::optional<std::uint32_t> tint);

    // Spawns missing puppets, then moves each one to its interpolated pose. local_pawn is only used
    // to put the puppet's feet where the remote player's capsule stands.
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* local_pawn, double now);

    // destroys the actors too
    void clear();

    std::size_t size() const { return m_puppets.size(); }

    // The player's spawned character, or null (not spawned yet, or only the fallback cube).
    RC::Unreal::UObject* character(core::PlayerId id) const;
    // The player's puppet actor, the fallback cube included; null until spawned.
    RC::Unreal::UObject* actor(core::PlayerId id) const;
    // Where the player's last transform put it; nullopt before any arrived.
    std::optional<core::Pose> newest(core::PlayerId id) const;

    // Above each spawned puppet's head.
    std::vector<NameTag> name_tags() const;

    bool is_puppet(const RC::Unreal::UObject* actor) const;

    // The game saves puppets like customers, so a loaded save can hold players that are no longer there.
    // After each load, removes every character with a player-only look that isn't a live puppet.
    void sweep_after_load() { m_sweep_due = true; }
    bool sweep_due() const { return m_sweep_due; }
    void sweep_leftovers(double now);

  private:
    // Players are played back this far behind: one 20 Hz send plus room for uneven arrival.
    static constexpr double k_delay = 0.075;

    struct Puppet
    {
        std::string name;
        std::string look; // character class path, empty until picked
        std::uint8_t body{};
        std::optional<std::uint32_t> tint;
        bool tinted{}; // the tint is on the spawned character, or there is none to put on
        core::Interpolator interp{k_delay};
        RC::Unreal::FWeakObjectPtr actor;
        double next_spawn_attempt{};
        bool character{};        // false for the cube
        float half_height{};     // the puppet's capsule, 0 for the cube
        float anim_base_speed{}; // BaseWalkAnimationMovementSpeed, the speed the walk cycle is made for
        core::Vec3 last_pos;
        double last_time{-1.0};
        float speed{}; // smoothed, horizontal
        bool running{};
        float walk_rate{-1.f}; // last one set, -1 for none yet
        std::optional<core::Vec3> face;
        std::optional<core::Vec3> stand;
        AnimStateWriter anim;
        RC::Unreal::FWeakObjectPtr seat_wanted;
        RC::Unreal::FWeakObjectPtr seat_failed; // not tried again until the seat changes
        PuppetSeat seated;
        bool sitting{};
        RC::Unreal::FWeakObjectPtr ride_wanted;
        RC::Unreal::FWeakObjectPtr ride_failed; // not tried again until the ride changes
        core::Vec3 ride_spot;
        Riding riding;
        PuppetCollision collision;
    };

    RC::Unreal::UObject* spawn(RC::Unreal::UWorld* world, core::PlayerId id, Puppet& p, const core::Pose& pose,
                               double now);
    // The chosen character if it is usable, else the one picked by id; empty while the AI manager isn't there.
    std::string pick_look(core::PlayerId id, const Puppet& p, double now);
    void apply_tint(RC::Unreal::UObject* actor, core::PlayerId id, Puppet& p);
    RC::Unreal::UObject* spawn_character(RC::Unreal::UWorld* world, Puppet& p, const core::Pose& pose);
    RC::Unreal::UObject* spawn_cube(RC::Unreal::UWorld* world, const core::Pose& pose);
    void animate(RC::Unreal::UObject* actor, Puppet& p, const core::Pose& pose, double now);
    // True while the puppet sits in a vehicle, which then carries it.
    bool update_seat(RC::Unreal::UObject* actor, core::PlayerId id, Puppet& p);
    // True while the puppet rides along on a vehicle, which then carries it.
    bool update_ride(RC::Unreal::UObject* actor, core::PlayerId id, Puppet& p);
    void update_collision(RC::Unreal::UObject* actor, core::PlayerId id, Puppet& p, const core::Vec3& at,
                          const std::optional<core::Capsule>& player);
    static void stand(Puppet& p);
    float player_walk_speed();
    // The local pawn's capsule where it stands now; its size is read again once a second.
    std::optional<core::Capsule> local_capsule(RC::Unreal::UObject* pawn, double now);

    std::map<core::PlayerId, Puppet> m_puppets;
    ReplicaSpawner m_spawner;
    PuppetLooks m_looks;
    bool m_sweep_due{true};
    bool m_save_skip_logged{};
    RC::Unreal::UObject* m_cube_class{};
    RC::Unreal::UObject* m_cube_mesh{};
    bool m_cube_resolved{};
    float m_walk_speed{-1.f}; // the player pawn's default MaxWalkSpeed, 0 if unknown
    RC::Unreal::FWeakObjectPtr m_capsule_pawn;
    std::optional<core::Capsule> m_capsule;
    double m_capsule_read{};
};

} // namespace gsscoop::game
