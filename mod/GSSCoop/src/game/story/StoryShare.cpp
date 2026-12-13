#include "StoryShare.h"

#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"

#include <format>
#include <optional>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_system = "quests";
constexpr std::size_t k_max_queued = 8;

constexpr const char* k_call_construct =
    "/Game/UI/OneTimeWidget/WBP_PhoneNotification.WBP_PhoneNotification_C:Construct";
constexpr const char* k_call_close = "/Game/UI/OneTimeWidget/WBP_PhoneNotification.WBP_PhoneNotification_C:AtEscClick";
constexpr const char* k_prologue_end =
    "/Game/Assets/Characters/Animations/Logic/Player_AnimationManager.Player_AnimationManager_C:PrologueEnd";
constexpr const char* k_prologue_finished =
    "/Game/Assets/Characters/Animations/Logic/Player_AnimationManager.Player_AnimationManager_C:Finishquest";
constexpr const char* k_biker_overlap = "/Game/Assets/Characters/Blueprints/Biker/BikerTrigger.BikerTrigger_C:"
                                        "BndEvt__Box_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__"
                                        "DelegateSignature";
constexpr const char* k_q32_finish = "/Game/Quests/MainQuestLine/Quest_32_PhoneCall3/MainGame_Q_32_O_01_PhoneCall3."
                                     "MainGame_Q_32_O_01_PhoneCall3_C:FinishObjective";

} // namespace

void StoryShare::install(HookRegistry& hooks)
{
    hooks.post(k_call_construct, k_system, [this](HookCall& call) {
        if (m_running)
        {
            m_phone.shown(call.self(), m_now);
        }
    });
    hooks.pre(k_call_close, k_system, [this](HookCall& call) {
        const auto type = m_running ? m_phone.closed_by_player(call.self()) : std::nullopt;
        if (type)
        {
            send_own({core::StoryCueKind::CallClosed, *type, false, m_local});
        }
    });
    hooks.pre(k_prologue_end, k_system, [this](HookCall& call) {
        if (!m_running || !m_scene.started(m_now))
        {
            return;
        }
        core::StoryCueMsg cue{core::StoryCueKind::PrologueEnd, 0, false, m_local};
        if (const auto pose = m_scene.player_pose(call.self()))
        {
            cue.flag = true;
            cue.spot = pose->pos;
            cue.yaw = pose->rot.yaw;
        }
        send_own(cue);
    });
    hooks.post(k_prologue_finished, k_system, [this](HookCall&) {
        if (m_running)
        {
            m_scene.finished(m_now);
        }
    });
    hooks.block(k_biker_overlap, k_system, [this](HookCall&) { return m_running && m_scene.trigger_blocked(); });
    hooks.block(k_q32_finish, k_system,
                [this](HookCall& call) { return m_running && m_scene.stale_finish(call.self(), m_now); });
}

void StoryShare::routes(SyncRouter& router)
{
    router.on<core::StoryCueMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::StoryCueMsg& m) { on_cue(ctx, from, m); });
    router.on<core::StoryStateMsg>([this](SyncContext&, core::PlayerId, const core::StoryStateMsg& m) {
        if (m_running && m_role == core::Role::Client)
        {
            m_state = m;
            m_have_state = true;
        }
    });
}

void StoryShare::start(SyncContext& ctx)
{
    SyncSystem::start(ctx);
    m_local = ctx.session.local_id();
    m_now = ctx.now;
}

void StoryShare::stop()
{
    SyncSystem::stop();
    m_phone.reset();
    m_scene.reset();
    m_vip.reset();
    m_cues.reset();
    m_ring.reset();
    m_follow.reset();
    m_poll.reset();
    m_state = {};
    m_have_state = false;
    m_outgoing.clear();
    m_incoming.clear();
}

void StoryShare::update(RC::Unreal::UWorld*, RC::Unreal::UObject* local_pawn, double now)
{
    if (!m_running)
    {
        return;
    }
    m_now = now;
    for (const PhoneCalls::Call& call : m_phone.take_answered(now))
    {
        send_own({core::StoryCueKind::PhoneCall, call.type, call.shelf_anim, m_local});
    }
    for (const core::StoryCueMsg& cue : m_incoming)
    {
        play(cue, now);
    }
    m_incoming.clear();
    m_scene.update(local_pawn, m_role == core::Role::Host, now);
}

void StoryShare::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        return;
    }
    m_now = ctx.now;
    for (const core::StoryCueMsg& cue : m_outgoing)
    {
        if (m_role == core::Role::Host)
        {
            ctx.out.broadcast(cue);
        }
        else
        {
            ctx.out.to_host(cue);
        }
    }
    m_outgoing.clear();
    if (m_poll.due(ctx.now))
    {
        if (m_role == core::Role::Host)
        {
            host_poll(ctx);
        }
        else
        {
            client_poll(ctx.now);
        }
    }
}

void StoryShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (m_running && m_have_state)
    {
        ctx.out.to_player(id, m_state);
    }
}

void StoryShare::send_own(core::StoryCueMsg cue)
{
    if (m_cues.first(cue.kind, cue.arg, m_now) && m_outgoing.size() < k_max_queued)
    {
        m_outgoing.push_back(cue);
    }
}

void StoryShare::on_cue(SyncContext& ctx, core::PlayerId from, core::StoryCueMsg cue)
{
    if (!m_running)
    {
        return;
    }
    if (m_role == core::Role::Host)
    {
        cue.player = from;
        ctx.out.broadcast_except(from, cue, core::Channel::Reliable);
    }
    else if (cue.player == m_local)
    {
        return;
    }
    if (m_incoming.size() < k_max_queued)
    {
        m_incoming.push_back(cue);
    }
}

void StoryShare::play(const core::StoryCueMsg& cue, double now)
{
    if (!m_cues.first(cue.kind, cue.arg, now))
    {
        log_verbose(k_system, std::format("player {}'s story moment {}/{} already played here", cue.player,
                                          static_cast<int>(cue.kind), cue.arg));
        return;
    }
    switch (cue.kind)
    {
    case core::StoryCueKind::PhoneCall:
        m_phone.play({cue.arg, cue.flag}, now);
        break;
    case core::StoryCueKind::PrologueEnd: {
        std::optional<core::Pose> spot;
        if (cue.flag)
        {
            spot = core::Pose{core::scene_spot(cue.spot, cue.yaw, cue.player, m_local), {0, cue.yaw, 0}, {}};
        }
        m_scene.request(now, spot);
        break;
    }
    case core::StoryCueKind::CallClosed:
        m_phone.close(cue.arg);
        break;
    }
}

void StoryShare::host_poll(SyncContext& ctx)
{
    core::StoryStateMsg state;
    if (const auto playing = m_phone.booth_playing(ctx.now))
    {
        m_ring.observe(*playing, ctx.now);
    }
    state.ringing = m_ring.ringing();
    state.vip = m_vip.host_vip(ctx.now);
    if (m_have_state && state == m_state)
    {
        return;
    }
    if (m_have_state && state.vip != m_state.vip)
    {
        log_info(k_system, std::format("the VIP is customer {} now (0 for none)", state.vip));
    }
    m_state = state;
    m_have_state = true;
    ctx.out.broadcast(state);
}

void StoryShare::client_poll(double now)
{
    if (!m_have_state)
    {
        return;
    }
    if (const auto playing = m_phone.booth_playing(now))
    {
        const bool local = m_ring.observe(*playing, now);
        switch (m_follow.decide(m_state.ringing, local, now))
        {
        case core::RingAction::Start:
            log_info(k_system, "the host's phone booth rings; made this one ring too");
            m_phone.start_ringing(now);
            break;
        case core::RingAction::Stop:
            log_info(k_system, "the host's phone booth stopped ringing; stopped this one");
            m_phone.stop_ringing(now);
            break;
        case core::RingAction::None:
            break;
        }
    }
    m_vip.follow(m_state.vip, now);
}

std::string StoryShare::dump() const
{
    const std::string scene = m_scene.describe();
    if (m_phone.played() == 0 && scene.empty())
    {
        return {};
    }
    return std::format("story: {} phone calls from other players played here{}{}", m_phone.played(),
                       scene.empty() ? "" : ", ", scene);
}

} // namespace gsscoop::game
