#pragma once
#include "core/Every.h"
#include "core/protocol/MirrorMessages.h"
#include "core/sync/FieldSync.h"
#include "game/SyncSystem.h"
#include "MirrorTargets.h"
#include "platform/Config.h"
#include "WorkerLookup.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
class FProperty;
} // namespace RC::Unreal

namespace gsscoop::game
{

class EntityRegistry;
struct FieldEntry;

// Copies the properties listed in the field table (MirrorTables.cpp) from the host to every client as
// export text. The host reads each entry every period and sends what changed; joiners get everything.
class FieldMirror final : public SyncSystem
{
  public:
    // config and workers must outlive this
    FieldMirror(const platform::Config& config, const WorkerLookup& workers) : m_config(config), m_workers(workers) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;

    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host

  private:
    void on_values(EntityRegistry& entities, const core::FieldValuesMsg& msg, double now); // client

    enum Problem
    {
        Unknown,
        Off,
        NoProperty,
        TooLong,
        WrongClass,
        BadText,
        NoAfterApply,
        Waiting,
        Applied,
        Reverted,
    };

    void read_entry(SyncContext& ctx, EntityRegistry& entities, std::uint16_t index, double now);
    void send_changes(SyncContext& ctx, std::uint16_t index, core::NetId entity, RC::Unreal::UObject* obj);
    std::optional<std::string> read_field(std::uint16_t index, std::size_t field, RC::Unreal::UObject* obj);
    // The property behind one field of an entry on this object, looked up by name once per class.
    RC::Unreal::FProperty* property(std::uint16_t index, std::size_t field, RC::Unreal::UObject* obj);
    // false if the object isn't there (yet); recheck: the host's kept values, put back if this game changed them
    bool apply(EntityRegistry& entities, const core::FieldValuesMsg& msg, double now, bool recheck = false);
    bool write_field(std::uint16_t index, RC::Unreal::UObject* obj, const core::TextValue& value);
    void after_apply(std::uint16_t index, RC::Unreal::UObject* obj, double now);
    void problem(std::uint16_t index, Problem kind, const std::string& what);

    RC::Unreal::UObject* find_object(const FieldEntry& entry, core::NetId entity, EntityRegistry& entities, double now);

    const platform::Config& m_config;
    const WorkerLookup& m_workers;
    std::vector<bool> m_active;
    struct KnownProperty
    {
        RC::Unreal::FWeakObjectPtr cls;
        RC::Unreal::FProperty* prop{};
    };

    std::vector<std::vector<std::string>> m_fields;
    // Per entry and field, the property for each class it was read on. Dropped with the session.
    std::vector<std::vector<std::vector<KnownProperty>>> m_props;
    core::FieldSync m_sync;
    SingletonCache m_singletons;
    ProblemLog m_problems;
    core::Every m_retry{1.0};
    core::Every m_recheck{1.0};
};

} // namespace gsscoop::game
