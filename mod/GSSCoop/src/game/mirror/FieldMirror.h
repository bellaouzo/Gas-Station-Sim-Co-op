#pragma once
#include "MirrorTargets.h"
#include "core/protocol/MirrorMessages.h"
#include "core/session/Session.h"
#include "core/sync/FieldSync.h"
#include "platform/Config.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class EntityRegistry;
struct FieldEntry;

// Copies the properties listed in the field table (MirrorTables.cpp) from the host to every client as
// export text. The host reads each entry every period and sends what changed; joiners get everything.
class FieldMirror
{
  public:
    void start(core::Role role, const platform::Config& config);
    void stop();

    void tick(core::Session& session, EntityRegistry& entities, double now);
    void on_join(core::Session& session, core::PlayerId id);                               // host
    void on_values(EntityRegistry& entities, const core::FieldValuesMsg& msg, double now);  // client

  private:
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
    };

    void read_entry(core::Session& session, EntityRegistry& entities, std::uint16_t index, double now);
    void send_changes(core::Session& session, std::uint16_t index, core::NetId entity, RC::Unreal::UObject* obj);
    std::optional<std::string> read_field(std::uint16_t index, RC::Unreal::UObject* obj, const std::string& name);
    // false if the object isn't there (yet)
    bool apply(EntityRegistry& entities, const core::FieldValuesMsg& msg, double now);
    bool write_field(std::uint16_t index, RC::Unreal::UObject* obj, const core::TextValue& value);
    void after_apply(std::uint16_t index, RC::Unreal::UObject* obj, double now);
    void problem(std::uint16_t index, Problem kind, const std::string& what);

    std::vector<bool> m_active;
    std::vector<std::vector<std::string>> m_fields;
    core::FieldSync m_sync;
    SingletonCache m_singletons;
    ProblemLog m_problems;
    core::Role m_role{core::Role::Host};
    bool m_running{};
    double m_next_retry{};
};

} // namespace gsscoop::game
