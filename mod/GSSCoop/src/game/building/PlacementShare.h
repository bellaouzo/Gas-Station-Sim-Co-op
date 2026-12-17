#pragma once
// Shelves and decorations placed, moved and removed in construction mode (docs/systems/building.md,
// "Implemented: placing"). The host names every piece and tells everyone where it stands; a client's own
// placing goes to the host as an action. Game thread only.
#include "core/Every.h"
#include "core/protocol/MessageList.h"
#include "core/protocol/PlacementMessages.h"
#include "core/session/Actions.h"
#include "core/sync/PlacementSync.h"
#include "game/mirror/MirrorTargets.h"
#include "game/SyncSystem.h"
#include "Placements.h"

#include <cstddef>
#include <set>
#include <span>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace gsscoop::game
{

class PlayerActions;

class PlacementShare final : public SyncSystem
{
  public:
    explicit PlacementShare(PlayerActions& actions) : m_actions(actions) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;

    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    static constexpr double k_scan_interval = 0.5;
    // After the player lets go of a piece: scans this often for k_release_window, so the put-down is seen
    // steady and sent without waiting out two ordinary scans.
    static constexpr double k_release_scan_interval = 0.1;
    static constexpr double k_release_window = 0.5;
    // A save spawns its pieces on the same spot everywhere; this allows for a snap after the load.
    static constexpr float k_match_cm = 50.f;
    // A request repeated after a lost answer lands on the spot the first one did.
    static constexpr float k_repeat_cm = 5.f;
    // A new piece must stay put this long before a client asks the host to place it.
    static constexpr double k_stranger_grace = 1.0;
    // Players place pieces within reach; anything farther (a preview, a far event) is not theirs.
    static constexpr float k_reach_cm = 2500.f;

    bool host() const { return m_role == core::Role::Host; }
    RC::Unreal::UWorld* world() const;
    bool near_player(const core::PieceSeen& s) const;
    void log_scan(const std::vector<core::PieceSeen>& seen);
    void host_scan(SyncContext& ctx, const std::vector<core::PieceSeen>& seen);
    void host_name(SyncContext& ctx, const std::vector<core::PieceSeen>& strangers);
    void client_scan(SyncContext& ctx, const std::vector<core::PieceSeen>& seen);
    void client_bind(SyncContext& ctx, const std::vector<core::PieceSeen>& seen);
    void client_settle(const std::vector<core::PieceSeen>& seen);
    void client_report(SyncContext& ctx, const std::vector<core::PieceSeen>& seen);
    void report_place(SyncContext& ctx, const core::PieceSeen& s);
    void report_move(SyncContext& ctx, core::NetId id, const core::PieceSeen& s);
    void report_remove(SyncContext& ctx, core::NetId id);
    void bind_piece(core::NetId id, core::EntityHandle handle, bool removable);
    // Puts a named piece where another machine says it stands and remembers where it really ended up.
    void apply_pose(core::NetId id, core::EntityHandle handle, const core::Vec3& pos, const core::Rot3& rot);
    void traffic(RC::Unreal::UObject* piece, bool placed); // host

    core::ActionReply on_place(core::PlayerId from, std::span<const std::uint8_t> args);                // host
    core::ActionReply on_move(core::PlayerId from, core::NetId id, std::span<const std::uint8_t> args); // host
    core::ActionReply on_remove(core::PlayerId from, core::NetId id);                                   // host
    void on_spawn(const core::PieceSpawnMsg& msg);                                                      // client
    void on_moved(const core::PieceMoveMsg& msg);                                                       // client
    void on_gone(core::NetId id);                                                                       // client
    void on_synced(const core::PiecesSyncedMsg& msg);                                                   // client

    PlayerActions& m_actions;
    core::PlacementSync m_table;
    Placements m_actors;
    SingletonCache m_singletons;
    EntityRegistry* m_entities{};
    RC::Unreal::FWeakObjectPtr m_world;
    RC::Unreal::FWeakObjectPtr m_pawn;
    core::PlayerId m_local{core::k_no_player};
    double m_now{};
    core::Every m_scan{k_scan_interval};
    core::Every m_release_scan{k_release_scan_interval};
    double m_released_at{-k_release_window};
    core::MessageList m_outgoing;         // host: from action handlers, sent on the next tick
    std::set<core::NetId> m_spawn_failed; // client: logged once each
    bool m_named{};                       // host: the pieces there at the start are named
    bool m_synced{};                      // client: the host's list has arrived
    bool m_settle_due{};                  // client: leave this game's own unnamed pieces alone
    bool m_reported{};                    // the first scan is logged in detail
    std::string m_hand;                   // what the player held last scan, for the log
    std::size_t m_placed{};
    std::size_t m_moved{};
    std::size_t m_removed{};
};

} // namespace gsscoop::game
