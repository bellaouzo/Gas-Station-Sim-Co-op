#pragma once
// Worker energy: the host sends each worker's GetEnergy when it changes, and a client brings its copy or
// replica to the same value with AddEnergy. Every other worker stat is a field mirror row
// (game/mirror/MirrorTables.cpp). Docs: docs/systems/workers.md. Game thread only.
#include "core/Every.h"
#include "core/sync/WorkerEnergy.h"
#include "game/mirror/WorkerLookup.h"
#include "game/SyncSystem.h"

namespace gsscoop::game
{

class WorkerStats final : public SyncSystem
{
  public:
    // workers must outlive this
    explicit WorkerStats(const WorkerLookup& workers) : m_workers(workers) {}

    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host

  private:
    void send_changes(SyncContext& ctx);
    void apply_unapplied();

    const WorkerLookup& m_workers;
    core::WorkerEnergy m_energy;
    core::Every m_poll{0.5};
    bool m_failed{};
    bool m_logged{}; // the first applied value is logged at info level, later ones verbose
};

} // namespace gsscoop::game
