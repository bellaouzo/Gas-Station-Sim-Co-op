#include "GestureShare.h"

#include "game/engine/ActorRead.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/items/ToolMeshes.h"
#include "game/shop/checkout/CheckoutWatch.h"

#include <format>
#include <map>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "players";

// The object's class name and its parents', without paths.
std::vector<std::string> class_chain(UObject* obj)
{
    std::vector<std::string> names;
    for (UClass* c = obj ? obj->GetClassPrivate() : nullptr; c; c = c->GetSuperClass())
    {
        names.push_back(narrow(c->GetName()));
    }
    return names;
}

core::Hands hands_of(UObject* handle, UObject* item)
{
    if (item)
    {
        return core::Hands::Item;
    }
    if (!handle)
    {
        return core::Hands::Empty;
    }
    // The nozzle and the pallet are not tools, but they keep the hands as busy.
    return is_a(handle, STR("BigTrashBag")) ? core::Hands::TrashBag : core::Hands::Tool;
}

} // namespace

void GestureShare::routes(SyncRouter& router)
{
    router.on<core::PlayerGestureMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::PlayerGestureMsg& m) { on_gesture(ctx, from, m); });
}

void GestureShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
}

void GestureShare::stop()
{
    m_anims.clear();
    forget_hands();
    m_gate.reset();
    m_out.clear();
    m_looping.clear();
    m_running = false;
}

void GestureShare::forget_hands()
{
    m_hands.reset();
    m_hands_seen = false;
    m_last_held = FWeakObjectPtr();
    m_last_class.clear();
    m_last_key = 0;
    m_pressed = false;
}

void GestureShare::update(UWorld* world, UObject* pawn, double now)
{
    if (!m_running)
    {
        return;
    }
    read_hands(pawn, now);
    hold_loops();
    m_anims.update(world, now);
}

void GestureShare::read_hands(UObject* pawn, double now)
{
    if (!pawn)
    {
        forget_hands();
        return;
    }
    UObject* held = m_items.in_hand(pawn);
    const core::EntityHandle key = handle_of(held);
    const bool changed = key != m_last_key || !m_hands_seen;
    if (changed || m_hands.settling())
    {
        // A weak pointer is null once the actor is destroyed, as a shelf does with a product put on it.
        UObject* last = m_last_held.Get();
        const bool last_exists = last && item_exists(last);
        const float pitch = changed ? view_rotation(pawn).pitch : 0.f;
        if (const auto gesture = m_hands.step(key, last_exists, pitch, now))
        {
            const bool pickup = *gesture == core::Gesture::PickUp || *gesture == core::Gesture::PickUpLow;
            send_later(*gesture, pickup && held ? short_class_name(class_path(held)) : m_last_class, now);
        }
        if (held && key != m_last_key)
        {
            m_last_held = FWeakObjectPtr(held);
            m_last_class = short_class_name(class_path(held));
        }
        m_last_key = key;
        m_hands_seen = true;
    }
    read_click(pawn, held, now);
}

// AGSSPlayerCharacter.bLMBPressed is the use button; DisplayedActor is what its prompt shows.
void GestureShare::read_click(UObject* pawn, UObject* held, double now)
{
    const bool pressed = read_bool_property(pawn, STR("bLMBPressed")).value_or(false);
    const bool clicked = pressed && !m_pressed;
    m_pressed = pressed;
    if (!clicked)
    {
        return;
    }
    UObject* target = actor_field(pawn, STR("DisplayedActor"));
    const auto names = class_chain(target);
    const auto hands = hands_of(actor_field(pawn, STR("HandleActor")), held);
    if (const auto gesture = core::click_gesture(names, hands))
    {
        send_later(*gesture, names.front(), now);
    }
}

void GestureShare::send_later(core::Gesture gesture, const std::string& what, double now)
{
    if (!m_gate.allow(now))
    {
        log_verbose(k_system, std::format("this player {} ({}): too soon after the last, not sent",
                                          core::gesture_name(gesture), what));
        return;
    }
    log_info(k_system, std::format("this player {} ({})", core::gesture_name(gesture), what));
    m_out.push_back(gesture);
}

void GestureShare::hold_loops()
{
    std::map<core::PlayerId, core::Gesture> loops;
    for (const auto& [id, fill] : m_watch.view().fills())
    {
        loops[id] = core::Gesture::Fuel;
    }
    for (const auto& [id, belt] : m_watch.view().belts())
    {
        loops[id] = core::Gesture::Scan;
    }
    for (const core::PlayerId id : m_looping)
    {
        if (!loops.contains(id))
        {
            m_anims.hold(id, std::nullopt);
        }
    }
    m_looping.clear();
    for (const auto& [id, gesture] : loops)
    {
        m_anims.hold(id, gesture);
        m_looping.insert(id);
    }
}

void GestureShare::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        m_out.clear();
        return;
    }
    for (const core::Gesture gesture : m_out)
    {
        core::PlayerGestureMsg msg{core::k_no_player, gesture};
        ++m_sent;
        if (ctx.role != core::Role::Host)
        {
            ctx.out.to_host(msg);
            continue;
        }
        msg.sender = ctx.session.local_id();
        ctx.out.broadcast(msg);
    }
    m_out.clear();
}

void GestureShare::on_gesture(SyncContext& ctx, core::PlayerId from, const core::PlayerGestureMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const core::PlayerId who = ctx.role == core::Role::Host ? from : msg.sender;
    if (who == core::k_no_player || who == ctx.session.local_id() || !ctx.session.has_player(who))
    {
        return;
    }
    if (ctx.role == core::Role::Host)
    {
        core::PlayerGestureMsg relay = msg;
        relay.sender = from;
        ctx.out.broadcast_except(from, relay, core::Channel::Reliable);
    }
    ++m_played;
    m_anims.play(who, msg.gesture, ctx.now);
}

void GestureShare::on_left(SyncContext&, core::PlayerId id)
{
    m_anims.forget(id);
    m_looping.erase(id);
}

std::string GestureShare::dump() const
{
    return std::format("gestures: {} sent, {} from others, {} at a register or pump", m_sent, m_played,
                       m_looping.size());
}

} // namespace gsscoop::game
