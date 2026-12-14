#pragma once
// game thread only
#include "core/Every.h"
#include "core/protocol/EntityMessages.h"
#include "core/protocol/MessageList.h"
#include "core/session/Session.h"
#include "core/sync/EntityTable.h"
#include "core/sync/IdIndex.h"

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class EntityRegistry
{
  public:
    void start(core::Role role);
    void stop();

    // host
    core::NetId add(RC::Unreal::UObject* actor);
    // returns how many were new
    std::size_t add_all_of(std::wstring_view class_name);
    // add_all_of now and on every check, for actors that stream in or come back later
    std::size_t track_all_of(std::wstring_view class_name);
    core::MessageList snapshot() const;
    core::MessageList take_outgoing();
    // An id from the same space, for systems that announce their own actors (customers).
    core::NetId allocate_id() { return m_table.allocate(); }
    // A placed actor was moved: joiners match it where it stands now.
    void set_pos(core::NetId id, const core::Vec3& pos);

    // client
    void on_bind(const core::EntityBindMsg& bind);
    void on_gone(core::NetId id);
    // after a resync's binds: drops ids the host no longer has
    void on_synced(std::uint32_t count);
    void bind_local(core::NetId id, RC::Unreal::UObject* actor);

    std::vector<core::NetId> ids() const { return m_table.ids(); }
    // The ids whose live actor passes test, ascending. The list is kept under key until an actor is bound
    // or dropped, so test may only look at what a live actor never changes, such as its class. An actor on
    // the list can still have died since: check actor(id).
    std::vector<core::NetId> ids_where(std::string_view key,
                                       const std::function<bool(RC::Unreal::UObject*)>& test) const;
    // ids_where for a class by its short name, subclasses included.
    std::vector<core::NetId> ids_of_class(std::wstring_view class_name) const;
    RC::Unreal::UObject* actor(core::NetId id) const;
    core::NetId id_of(RC::Unreal::UObject* actor) const;
    const core::EntityTable& table() const { return m_table; }

    void tick(double now);

  private:
    std::size_t add_each(const std::vector<RC::Unreal::UObject*>& actors);
    bool resolve(core::NetId id);
    void resolve_unbound();
    void resolve_placed(const std::string& key, const std::vector<core::NetId>& ids,
                        const std::vector<RC::Unreal::UObject*>& found);
    void attach(core::NetId id, RC::Unreal::UObject* actor);
    void drop_dead();
    void rescan();
    void log_progress();

    core::EntityTable m_table;
    core::BindRun m_run;
    std::unordered_map<core::NetId, RC::Unreal::FWeakObjectPtr> m_actors;
    mutable core::IdIndex m_index;
    core::MessageList m_outgoing;
    std::vector<std::wstring> m_tracked;
    core::Role m_role{core::Role::Host};
    bool m_running{};
    core::Every m_check{2.0};
    std::size_t m_logged_bound{static_cast<std::size_t>(-1)};
    std::size_t m_logged_total{};
};

} // namespace gsscoop::game
