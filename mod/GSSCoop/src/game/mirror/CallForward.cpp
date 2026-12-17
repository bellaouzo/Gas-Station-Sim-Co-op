#include "CallForward.h"

#include "core/sync/FieldSync.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/PropertyText.h"
#include "MirrorTables.h"

#include <algorithm>
#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/UFunction.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "forward";

} // namespace

void CallForward::install(HookRegistry& hooks)
{
    const platform::Config& config = m_config;
    m_active.clear();
    m_keep_default.clear();
    const auto calls = call_entries();
    for (std::uint16_t i = 0; i < calls.size(); ++i)
    {
        const CallEntry& entry = calls[i];
        m_active.push_back(entry_on(config, config.replay_host_calls, entry.gate));
        std::vector<std::string> names;
        for (const auto name : core::split_names(entry.keep_default))
        {
            names.emplace_back(name);
        }
        m_keep_default.push_back(std::move(names));
        if (!m_active[i])
        {
            continue;
        }
        hooks.on(
            entry.path, k_system, [this, i](HookCall& call) { on_pre(i, call); }, [this, i](HookCall&) { on_post(i); });
        if (entry.block_local)
        {
            hooks.block(entry.path, k_system, [this, i](HookCall&) { return on_block(i); });
        }
    }
}

void CallForward::routes(SyncRouter& router)
{
    router.on<core::ForwardedCallMsg>([this](SyncContext& ctx, core::PlayerId, const core::ForwardedCallMsg& m) {
        on_call(ctx.entities, m, ctx.now);
    });
}

void CallForward::start(SyncContext& ctx)
{
    stop();
    const core::Role role = ctx.role;
    m_role = role;
    m_entities = &ctx.entities;
    m_running = true;
    const auto calls = call_entries();
    for (std::size_t i = 0; i < m_active.size(); ++i)
    {
        if (m_active[i])
        {
            log_info(k_system, role == core::Role::Host ? std::format("repeating {} on clients", calls[i].path)
                                                        : std::format("repeating the host's {}", calls[i].path));
        }
    }
}

void CallForward::stop()
{
    m_running = false;
    m_entities = nullptr;
    m_open.clear();
    m_outgoing.clear();
    m_singletons.clear();
    m_problems.clear();
}

void CallForward::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        return;
    }
    // The tick never runs inside a game call, so anything still open lost its post hook.
    m_open.clear();
    for (const auto& msg : m_outgoing)
    {
        ctx.out.broadcast(msg);
    }
    m_outgoing.clear();
}

void CallForward::on_pre(std::uint16_t index, HookCall& call)
{
    if (!m_running || m_role != core::Role::Host || replaying())
    {
        return;
    }
    // Calls never span frames; any still open from an earlier one lost its post hook.
    const std::uint64_t frame = HookRegistry::frame();
    if (std::exchange(m_open_frame, frame) != frame)
    {
        m_open.clear();
    }
    m_open.push_back(m_open.empty() ? capture(index, call) : std::nullopt);
}

void CallForward::on_post(std::uint16_t index)
{
    if (!m_running || m_role != core::Role::Host || replaying() || m_open.empty() ||
        m_open_frame != HookRegistry::frame())
    {
        return;
    }
    auto msg = std::move(m_open.back());
    m_open.pop_back();
    if (msg)
    {
        problem(index, Sent, "sent a call to the clients; later ones are logged only with ExtraLogging");
        trace(core::LogCat::Mirror, k_system, "sending {}", call_entries()[index].path);
        m_outgoing.push(*msg);
    }
}

bool CallForward::on_block(std::uint16_t index)
{
    if (!m_running || m_role != core::Role::Client || replaying())
    {
        return false;
    }
    problem(index, Blocked, "skipped this game's own call; the host's calls are repeated instead");
    return true;
}

std::optional<core::ForwardedCallMsg> CallForward::capture(std::uint16_t index, HookCall& call)
{
    const CallEntry& entry = call_entries()[index];
    core::ForwardedCallMsg msg{index, core::k_no_entity, {}};
    if (entry.target == Target::Entities)
    {
        msg.entity = m_entities ? m_entities->id_of(call.self()) : core::k_no_entity;
    }
    else if (entry.target == Target::Customers)
    {
        msg.entity = m_customers.customer_id(call.self());
    }
    if (entry.target != Target::Singleton && msg.entity == core::k_no_entity)
    {
        problem(index, NotEntity, "ran on an object that isn't a shared entity; not sent");
        return std::nullopt;
    }
    const auto params = function_params(call.function());
    const auto& keep = m_keep_default[index];
    for (std::size_t i = 0; i < params.size() && i < 256; ++i)
    {
        FProperty* param = params[i];
        // Pure outputs hold nothing yet when the call starts.
        if (param->HasAnyPropertyFlags(CPF_OutParm) && !param->HasAnyPropertyFlags(CPF_ReferenceParm))
        {
            continue;
        }
        const std::string name = narrow(param->GetName());
        void* value = param_value(param, call.locals(), call.frame());
        if (!value || std::find(keep.begin(), keep.end(), name) != keep.end())
        {
            continue;
        }
        std::string text = export_text(param, value, call.self());
        if (text.size() > core::k_max_mirror_text)
        {
            problem(index, TooLong, std::format("'{}' is too long as text; the call isn't sent", name));
            return std::nullopt;
        }
        msg.args.push_back(core::TextValue{static_cast<std::uint8_t>(i), core::text_bytes(text)});
    }
    return msg;
}

void CallForward::on_call(EntityRegistry& entities, const core::ForwardedCallMsg& msg, double now)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    if (msg.entry >= m_active.size())
    {
        problem(msg.entry, Unknown, "the host sent a call this build doesn't have");
        return;
    }
    if (!m_active[msg.entry])
    {
        problem(msg.entry, Off, "the host repeats it but it is switched off here; ignored");
        return;
    }
    const CallEntry& entry = call_entries()[msg.entry];
    UObject* obj = target(entities, msg.entry, msg.entity, now);
    if (!obj)
    {
        return;
    }
    auto* fn = find_object_as<UFunction>(widen(entry.path));
    if (!fn)
    {
        problem(msg.entry, NoFunction, "the function isn't loaded here; dropped");
        return;
    }
    ParmsBlock parms(fn);
    if (!fill_args(msg.entry, fn, parms.data(), obj, msg.args))
    {
        return;
    }
    {
        ReplayScope replay;
        obj->ProcessEvent(fn, parms.data());
    }
    problem(msg.entry, Replayed, "repeated the host's call; later ones are logged only with ExtraLogging");
    trace(core::LogCat::Mirror, k_system, "repeated {}", entry.path);
}

UObject* CallForward::target(EntityRegistry& entities, std::uint16_t index, core::NetId entity, double now)
{
    const CallEntry& entry = call_entries()[index];
    const std::wstring cls = class_of_path(entry.path);
    if (entry.target == Target::Singleton)
    {
        UObject* obj = m_singletons.find(cls, now);
        if (!obj)
        {
            problem(index, NoTarget, std::format("no {} here; dropped", narrow(cls)));
        }
        return obj;
    }
    UObject* obj = entry.target == Target::Customers ? m_customers.replica(entity) : entities.actor(entity);
    if (!obj)
    {
        problem(index, NoTarget, std::format("entity {} isn't resolved here; dropped", entity));
        return nullptr;
    }
    if (!is_a(obj, cls))
    {
        problem(index, WrongClass, std::format("entity {} is not a {}; dropped", entity, narrow(cls)));
        return nullptr;
    }
    return obj;
}

bool CallForward::fill_args(std::uint16_t index, UFunction* fn, std::uint8_t* parms, UObject* obj,
                            const std::vector<core::TextValue>& args)
{
    const auto params = function_params(fn);
    for (const auto& arg : args)
    {
        if (arg.index >= params.size())
        {
            problem(index, BadArg, std::format("the host sent argument {} of {}; dropped", arg.index, params.size()));
            return false;
        }
        FProperty* param = params[arg.index];
        const std::string text = core::bytes_text(arg.text);
        if (!import_text(param, param->ContainerPtrToValuePtr<void>(parms), text, obj))
        {
            problem(index, BadArg,
                    std::format("'{}' didn't take the host's text: {}; dropped", narrow(param->GetName()), text));
            return false;
        }
    }
    return true;
}

void CallForward::problem(std::uint16_t index, Problem kind, const std::string& what)
{
    if (!m_problems.first(index, kind))
    {
        return;
    }
    const std::string name =
        index < call_entries().size() ? std::string(call_entries()[index].path) : std::format("call {}", index);
    if (kind == Blocked || kind == Replayed || kind == Sent)
    {
        log_info(k_system, std::format("{}: {}", name, what));
    }
    else
    {
        log_warn(k_system, std::format("{}: {} (logged once)", name, what));
    }
}

} // namespace gsscoop::game
