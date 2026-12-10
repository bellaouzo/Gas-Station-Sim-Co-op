#pragma once
#include "core/Every.h"
#include "core/protocol/UnlockMessages.h"
#include "core/sync/UnlockSync.h"
#include "game/engine/CachedObject.h"
#include "game/SyncSystem.h"

#include <cstddef>
#include <optional>
#include <string>

namespace gsscoop::game
{

// The host's unlock tags on every machine (docs/systems/building.md, "Implemented: unlock tags"). The host
// polls its ActionManagerSubsystem, since some tags are set natively without a setter call, and sends
// every tag on change and to joiners. A client sets the ones its game has in another state.
class UnlockShare final : public SyncSystem
{
  public:
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    static constexpr double k_poll_interval = 1.0;

    RC::Unreal::UObject* manager(double now);
    void host_poll(SyncContext& ctx);
    void client_apply(double now);

    SingletonCache m_singletons;
    core::Every m_poll{k_poll_interval};
    core::UnlockBroadcast m_broadcast;
    std::optional<core::UnlockTagsMsg> m_host; // client: the host's last tags
    bool m_pending{};                          // client: m_host not applied yet
    bool m_missing_logged{};
    std::size_t m_sent{};
    std::size_t m_applied{};
};

} // namespace gsscoop::game
