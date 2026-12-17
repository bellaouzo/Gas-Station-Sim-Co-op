#pragma once
// Trash bin fill (docs/systems/maintenance.md, "Implemented: trash bins"). The host owns every bin's
// capacity: a client reports its player's throws, asks before emptying a bin into its bag, and keeps its
// bins at the host's values. Game thread only.
#include "core/CallDepth.h"
#include "core/Every.h"
#include "core/protocol/BinMessages.h"
#include "core/session/Actions.h"
#include "core/sync/BinSync.h"
#include "game/SyncSystem.h"

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace gsscoop::game
{

class HookCall;
class Notices;
class PlayerActions;

class BinShare final : public SyncSystem
{
  public:
    BinShare(PlayerActions& actions, Notices& notices) : m_actions(actions), m_notices(notices) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;

    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    static constexpr double k_poll_interval = 0.25;
    // A client's bin may differ from the host's this long (a throw on its way) before it is put back.
    static constexpr double k_drift_grace = 2.0;
    // An item this player let go of may land in a bin this long after its UseItem returned.
    static constexpr double k_landing_window = 5.0;

    struct Ask
    {
        core::NetId bin{core::k_no_entity};
        RC::Unreal::FWeakObjectPtr actor;
        RC::Unreal::FWeakObjectPtr pawn;
        RC::Unreal::FWeakObjectPtr component;
        bool sent{};
        bool done{}; // this game already emptied the bin and made the bag; only the host is left
    };

    bool host() const { return m_role == core::Role::Host; }
    core::NetId bin_id(RC::Unreal::UObject* bin) const;
    std::map<core::NetId, core::BinLevel> levels() const;
    void host_tick(SyncContext& ctx);
    void client_tick(SyncContext& ctx);
    void note_count(std::size_t named);

    bool blocks_overlap(RC::Unreal::UObject* bin, RC::Unreal::UObject* other);
    void apply_level(RC::Unreal::UObject* bin, core::NetId id, const core::BinLevel& level, const char* how);
    void on_fill(HookCall& call);                  // client
    bool on_empty_click(HookCall& call);           // client
    void on_local_empty(RC::Unreal::UObject* bin); // client

    void on_state(const core::BinStateMsg& msg);                           // client
    void on_remote_fill(core::PlayerId from, const core::BinFillMsg& msg); // host
    core::ActionReply on_empty(core::PlayerId from, core::NetId bin);      // host
    void on_empty_answer(const core::ActionOutcome& outcome);              // client

    PlayerActions& m_actions;
    Notices& m_notices;
    core::BinSync m_sync;
    EntityRegistry* m_entities{};
    RC::Unreal::FWeakObjectPtr m_pawn;
    double m_now{};
    core::Every m_poll{k_poll_interval};
    core::CallDepth m_using;                           // depth of the local player's Item:UseItem calls this frame
    int m_landing{};                                   // an item this player let go of is landing in a bin right now
    std::map<RC::Unreal::UObject*, double> m_released; // compared by address only, never dereferenced
    bool m_redrawn{};
    bool m_applying{};
    bool m_passing{};            // the bin click this mod runs itself
    core::CallDepth m_bagging;   // inside the trash bag tool's click, which empties the bin it points at
    core::CallDepth m_vacuuming; // inside a vacuum gun shot's CleanTrashBin, which empties the bins it passes
    float m_empty_before{};
    std::vector<core::BinFillMsg> m_fills;
    std::optional<Ask> m_ask;
    std::size_t m_blocked{};
    std::size_t m_reported{};
    std::size_t m_fixed{};
    std::size_t m_emptied{};
    std::size_t m_named{static_cast<std::size_t>(-1)};
    bool m_warned_unnamed{};
    std::optional<double> m_unnamed_since;
};

} // namespace gsscoop::game
