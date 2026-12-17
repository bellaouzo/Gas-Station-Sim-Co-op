#include "PuppetManager.h"

#include "core/protocol/CustomerMessages.h"
#include "core/sync/PlayerStyles.h"
#include "game/customers/replicas/CustomerAnimState.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "PuppetTint.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <iterator>
#include <Unreal/AActor.hpp>
#include <Unreal/FHitResult.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UFunction.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/World.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::AActor;
using RC::Unreal::FRotator;
using RC::Unreal::FVector;
using RC::Unreal::UClass;
using RC::Unreal::UObject;

constexpr double k_spawn_retry = 2.0;
constexpr double k_capsule_refresh = 1.0;
constexpr float k_tag_margin = 30.f;       // cm above the capsule top
constexpr float k_head_tag_margin = 40.f;  // cm above a seated driver's head bone
constexpr float k_cube_tag_height = 120.f; // the cube is 180 cm tall, centred on its location
constexpr float k_face_min_cm = 30.f;      // closer than this, facing a target would spin the puppet

// Running starts above this share of the player's walk speed and stops below the second one.
constexpr float k_run_enter = 1.2f;
constexpr float k_run_exit = 1.1f;
constexpr float k_speed_smoothing = 0.15f; // seconds
constexpr float k_moving = 10.f;           // cm/s
constexpr float k_min_walk_rate = 0.5f;
constexpr float k_max_walk_rate = 2.f;
constexpr float k_walk_rate_step = 0.01f; // smaller changes aren't visible
// EMovementGroundType
constexpr std::uint8_t k_ground_walk = 0;
constexpr std::uint8_t k_ground_run = 2;

// Engine meshes that are usually cooked into shipping games; first one found wins.
constexpr const RC::CharType* k_cube_meshes[] = {
    STR("/Engine/BasicShapes/Cube.Cube"),
    STR("/Engine/BasicShapes/Cylinder.Cylinder"),
    STR("/Engine/EngineMeshes/Sphere.Sphere"),
};

// AAICharacterBase
const Prop<float> k_walk_speed_multiplier{L"AnimationWalkSpeedMultiplier"};
const Prop<float> k_base_walk_speed{L"BaseWalkAnimationMovementSpeed"};
// The new body animation Blueprints; the older models' one has none.
const Prop<float> k_anim_walk_speed_multiplier{L"Animation Walk Speed Multiplier", Miss::Quiet};
const Prop<float> k_max_walk_speed{L"MaxWalkSpeed"};
const LayoutTable k_layout{
    "player puppets",
    {{L"/Script/GSS2.AICharacterBase", {&k_walk_speed_multiplier, &k_base_walk_speed}},
     {L"/Script/Engine.CharacterMovementComponent", {&k_max_walk_speed}},
     {L"/Game/Assets/Characters/NewBaseMesh/NPC_NBM_Male_AnimBp.NPC_NBM_Male_AnimBp_C",
      {&k_anim_walk_speed_multiplier}},
     {L"/Game/Assets/Characters/NewBaseMesh/Female/NPC_NBM_Female_AnimBp.NPC_NBM_Female_AnimBp_C",
      {&k_anim_walk_speed_multiplier}}}};

void set_ground_type(UObject* actor, std::uint8_t type)
{
    FunctionCall call(actor, STR("SetMovementGroundType"));
    if (call.set<std::uint8_t>("NewMovementGroundType", type))
    {
        call.invoke();
    }
}

// The character keeps it and its body animation copies it; set both so the walk cycle matches at once.
void set_walk_rate(UObject* actor, float rate)
{
    k_walk_speed_multiplier.set(actor, rate);
    k_anim_walk_speed_multiplier.set(anim_instance(field_object(actor, STR("Mesh"))), rate);
}

} // namespace

bool PuppetManager::check_layout(std::string_view system)
{
    const bool own = game::check_layout(system, k_layout);
    const bool collision = PuppetCollision::check_layout(system);
    return check_anim_layout(system) && own && collision;
}

void PuppetManager::add(const core::PlayerInfo& player)
{
    auto& p = m_puppets[player.id];
    p.name = player.name;
    log_info("game", std::format("player {} '{}' joined", player.id, player.name));
}

void PuppetManager::remove(core::PlayerId id)
{
    const auto it = m_puppets.find(id);
    if (it == m_puppets.end())
    {
        return;
    }
    stand(it->second);
    destroy_actor(it->second.actor);
    log_info("game", std::format("player {} '{}' left", id, it->second.name));
    m_puppets.erase(it);
}

void PuppetManager::push(const core::PlayerTransform& transform, double now)
{
    // A transform can arrive before PlayerJoined on a lossy start; create the entry anyway.
    m_puppets[transform.id].interp.push(transform, now);
}

std::optional<core::Pose> PuppetManager::newest(core::PlayerId id) const
{
    const auto it = m_puppets.find(id);
    return it == m_puppets.end() ? std::nullopt : it->second.interp.newest();
}

void PuppetManager::set_style(core::PlayerId id, std::uint8_t body, std::optional<std::uint32_t> tint)
{
    const auto it = m_puppets.find(id);
    if (it == m_puppets.end())
    {
        return;
    }
    Puppet& p = it->second;
    if (p.body != body)
    {
        p.body = body;
        if (!p.look.empty())
        {
            log_info("game", std::format("player {} '{}' changed character to {}", id, p.name, core::body_name(body)));
            stand(p);
            destroy_actor(p.actor);
            p.look.clear();
            p.next_spawn_attempt = 0.0;
        }
    }
    if (p.tint != tint)
    {
        p.tint = tint;
        p.tinted = false;
    }
}

void PuppetManager::face(core::PlayerId id, std::optional<core::Vec3> target)
{
    if (auto it = m_puppets.find(id); it != m_puppets.end())
    {
        it->second.face = target;
    }
}

void PuppetManager::stand_at(core::PlayerId id, std::optional<core::Vec3> spot)
{
    auto it = m_puppets.find(id);
    if (it == m_puppets.end())
    {
        return;
    }
    auto& stand = it->second.stand;
    const bool same = stand.has_value() == spot.has_value() &&
                      (!spot || (stand->x == spot->x && stand->y == spot->y && stand->z == spot->z));
    if (!same)
    {
        stand = spot;
        it->second.last_time = -1.0; // the jump isn't a walk
    }
}

void PuppetManager::seat(core::PlayerId id, UObject* vehicle)
{
    if (auto it = m_puppets.find(id); it != m_puppets.end())
    {
        it->second.seat_wanted = vehicle ? RC::Unreal::FWeakObjectPtr(vehicle) : RC::Unreal::FWeakObjectPtr();
    }
}

void PuppetManager::ride(core::PlayerId id, UObject* vehicle, const core::Vec3& spot)
{
    if (auto it = m_puppets.find(id); it != m_puppets.end())
    {
        it->second.ride_wanted = vehicle ? RC::Unreal::FWeakObjectPtr(vehicle) : RC::Unreal::FWeakObjectPtr();
        it->second.ride_spot = spot;
    }
}

void PuppetManager::update_collision(UObject* actor, core::PlayerId id, Puppet& p, const core::Vec3& at,
                                     const std::optional<core::Capsule>& player)
{
    // A driver's puppet that couldn't be seated stands inside the vehicle.
    if (p.seat_wanted.Get())
    {
        p.collision.off(actor);
    }
    else if (p.collision.follow(actor, at, p.half_height, player))
    {
        log_verbose("game", std::format("player {}'s puppet {}", id,
                                        p.collision.blocking() ? "blocks you" : "is inside you; you pass until apart"));
    }
}

void PuppetManager::stand(Puppet& p)
{
    if (p.sitting)
    {
        stand_up(p.actor.Get(), p.seated);
        p.sitting = false;
    }
}

bool PuppetManager::update_ride(UObject* actor, core::PlayerId id, Puppet& p)
{
    UObject* want = p.character && !p.seat_wanted.Get() ? p.ride_wanted.Get() : nullptr;
    const core::Vec3& spot = p.ride_spot;
    const bool moved = p.riding.spot.x != spot.x || p.riding.spot.y != spot.y || p.riding.spot.z != spot.z;
    if (p.riding.on() && (!want || p.riding.vehicle.Get() != want || moved))
    {
        get_off(p.riding, std::nullopt);
        p.last_time = -1.0;
        log_info("game", std::format("player {} got off; their character walks again", id));
    }
    if (want && !p.riding.on() && p.ride_failed.Get() != want)
    {
        const bool on = get_on(actor, want, spot, true, p.riding);
        p.ride_failed = on ? RC::Unreal::FWeakObjectPtr() : RC::Unreal::FWeakObjectPtr(want);
        log_info("game", std::format("player {} rides along on {}{}", id, narrow(want->GetName()),
                                     on ? "" : "; could not put their character on it"));
    }
    return p.riding.on();
}

bool PuppetManager::update_seat(UObject* actor, core::PlayerId id, Puppet& p)
{
    UObject* want = p.character ? p.seat_wanted.Get() : nullptr;
    if (p.sitting && (!want || p.seated.vehicle.Get() != want))
    {
        stand(p);
        p.last_time = -1.0;
        log_info("game", std::format("player {} got out; their character stands again", id));
    }
    if (want && !p.sitting && p.seat_failed.Get() != want)
    {
        p.sitting = sit_in(actor, want, p.seated);
        p.seat_failed = p.sitting ? RC::Unreal::FWeakObjectPtr() : RC::Unreal::FWeakObjectPtr(want);
        log_info("game", std::format("player {} is driving; {}", id,
                                     p.sitting ? "the vehicle shows its own driver"
                                               : "could not hide their character, it stays where they got in"));
    }
    return p.sitting;
}

void PuppetManager::clear()
{
    for (auto& [id, p] : m_puppets)
    {
        stand(p);
        destroy_actor(p.actor);
    }
    m_puppets.clear();
    m_looks.clear();
}

void PuppetManager::install(HookRegistry& hooks)
{
    // A save asks every AI human this once and leaves the graffiti NPC out; a puppet answers yes too.
    hooks.post("/Game/Blueprints/AICharacters/AIHumanBase_BP.AIHumanBase_BP_C:IsDennisClass_Helper", "game",
               [this](HookCall& call) {
                   if (is_puppet(call.self()) && call.set_return(true) && !std::exchange(m_save_skip_logged, true))
                   {
                       log_info("game", "leaving player characters out of the save");
                   }
               });
}

bool PuppetManager::is_puppet(const UObject* actor) const
{
    if (!actor)
    {
        return false;
    }
    for (const auto& [id, p] : m_puppets)
    {
        if (p.actor.Get() == actor)
        {
            return true;
        }
    }
    return false;
}

void PuppetManager::sweep_leftovers(double now)
{
    const auto classes = m_looks.player_only_classes(m_spawner, now);
    if (classes.empty())
    {
        return; // AI manager not there yet, or every look is also an NPC's
    }
    m_sweep_due = false;
    std::size_t removed = 0;
    for (const auto& name : classes)
    {
        const auto wide = widen(name);
        std::vector<UObject*> found;
        find_all_of(wide, found);
        for (UObject* obj : found)
        {
            // FindAllOf also returns subclasses, and every NBM customer derives from the bare NBM bodies.
            if (!live_actor(obj) || is_puppet(obj) || obj->GetClassPrivate()->GetName() != wide)
            {
                continue;
            }
            // The game's own despawn ends its tasks and frees any queue spot; a car it had goes too.
            RC::Unreal::FWeakObjectPtr car(actor_field(obj, STR("Vehicle")));
            RC::Unreal::FWeakObjectPtr weak(obj);
            if (!FunctionCall(obj, STR("DestroySelf")).invoke())
            {
                destroy_actor(weak);
            }
            destroy_actor(car);
            ++removed;
        }
    }
    if (removed > 0)
    {
        log_info("game", std::format("removed {} player character(s) the loaded save still had", removed));
    }
}

UObject* PuppetManager::character(core::PlayerId id) const
{
    const auto it = m_puppets.find(id);
    if (it == m_puppets.end() || !it->second.character)
    {
        return nullptr;
    }
    UObject* actor = it->second.actor.Get();
    return actor && !actor->IsUnreachable() ? actor : nullptr;
}

UObject* PuppetManager::actor(core::PlayerId id) const
{
    const auto it = m_puppets.find(id);
    UObject* actor = it == m_puppets.end() ? nullptr : it->second.actor.Get();
    return actor && !actor->IsUnreachable() ? actor : nullptr;
}

std::vector<NameTag> PuppetManager::name_tags() const
{
    std::vector<NameTag> tags;
    for (const auto& [id, p] : m_puppets)
    {
        auto* actor = static_cast<AActor*>(p.actor.Get());
        if (!actor || p.name.empty())
        {
            continue;
        }
        if (const auto head = p.sitting ? driver_head(p.seated) : std::nullopt)
        {
            tags.push_back({head->x, head->y, head->z + k_head_tag_margin, p.name, id});
            continue;
        }
        const auto loc = actor->K2_GetActorLocation();
        const float above = p.character && p.half_height > 0.f ? p.half_height + k_tag_margin : k_cube_tag_height;
        tags.push_back({static_cast<float>(loc.X()), static_cast<float>(loc.Y()), static_cast<float>(loc.Z()) + above,
                        p.name, id});
    }
    return tags;
}

std::optional<core::Capsule> PuppetManager::local_capsule(UObject* pawn, double now)
{
    if (!pawn)
    {
        return std::nullopt;
    }
    if (!m_capsule || m_capsule_pawn.Get() != pawn || now - m_capsule_read >= k_capsule_refresh)
    {
        m_capsule = pawn_capsule(pawn);
        m_capsule_pawn = RC::Unreal::FWeakObjectPtr(pawn);
        m_capsule_read = now;
        return m_capsule;
    }
    m_capsule->centre = actor_location(pawn);
    return m_capsule;
}

void PuppetManager::update(RC::Unreal::UWorld* world, UObject* local_pawn, double now)
{
    if (!world)
    {
        return;
    }
    m_looks.warm(m_spawner, now);
    // Every player has the same pawn class, so the local capsule says how high a remote one's centre is.
    const auto player = local_capsule(local_pawn, now);
    const float player_half = player ? player->half_height : 0.f;
    for (auto& [id, p] : m_puppets)
    {
        auto pose = p.interp.sample(now);
        if (!pose)
        {
            continue; // no transform yet
        }
        UObject* actor = p.actor.Get();
        if (!actor)
        {
            if (now < p.next_spawn_attempt)
            {
                continue;
            }
            p.next_spawn_attempt = now + k_spawn_retry;
            actor = spawn(world, id, p, *pose, now);
            if (!actor)
            {
                continue;
            }
        }
        if (!p.tinted)
        {
            apply_tint(actor, id, p);
        }
        if (update_ride(actor, id, p))
        {
            p.collision.off(actor);
            continue;
        }
        if (update_seat(actor, id, p))
        {
            p.collision.off(actor);
            continue;
        }
        pose->rot.pitch = 0.f; // the pawn turns with yaw only; pitch is the camera
        pose->rot.roll = 0.f;
        if (p.stand)
        {
            pose->pos.x = p.stand->x;
            pose->pos.y = p.stand->y;
        }
        if (p.face)
        {
            const float dx = p.face->x - pose->pos.x, dy = p.face->y - pose->pos.y;
            if (dx * dx + dy * dy > k_face_min_cm * k_face_min_cm)
            {
                pose->rot.yaw = std::atan2(dy, dx) * 57.29578f;
            }
        }
        if (p.character && player_half > 0.f && p.half_height > 0.f)
        {
            pose->pos.z += p.half_height - player_half; // same feet height
        }
        place_actor(actor, *pose);
        if (p.character)
        {
            update_collision(actor, id, p, pose->pos, player);
            animate(actor, p, *pose, now);
        }
    }
}

UObject* PuppetManager::spawn(RC::Unreal::UWorld* world, core::PlayerId id, Puppet& p, const core::Pose& pose,
                              double now)
{
    if (p.look.empty())
    {
        p.look = pick_look(id, p, now);
        if (p.look.empty())
        {
            return nullptr; // the game's AI manager isn't there yet
        }
    }
    p.collision = PuppetCollision{};
    UObject* actor = spawn_character(world, p, pose);
    if (!actor)
    {
        actor = spawn_cube(world, pose);
        p.character = false;
        p.half_height = 0.f;
    }
    if (!actor)
    {
        log_warn("game", std::format("could not spawn puppet for '{}'", p.name));
        return nullptr;
    }
    p.actor = RC::Unreal::FWeakObjectPtr(actor);
    p.last_time = -1.0;
    p.sitting = false;
    p.seated = PuppetSeat{};
    p.seat_failed = RC::Unreal::FWeakObjectPtr();
    p.riding = Riding{};
    p.ride_failed = RC::Unreal::FWeakObjectPtr();
    p.tinted = false;
    log_info("game",
             std::format("spawned puppet for '{}' ({})", p.name, p.character ? short_class_name(p.look) : "cube"));
    return actor;
}

std::string PuppetManager::pick_look(core::PlayerId id, const Puppet& p, double now)
{
    if (std::string chosen = m_looks.chosen(p.body, m_spawner, now); !chosen.empty())
    {
        return chosen;
    }
    std::string look = m_looks.for_player(id, m_spawner, now);
    if (p.body != core::k_style_auto && !look.empty())
    {
        log_warn("game", std::format("player {} chose {}, which isn't loaded or is an NPC's here; showing {}", id,
                                     core::body_name(p.body), short_class_name(look)));
    }
    return look;
}

void PuppetManager::apply_tint(UObject* actor, core::PlayerId id, Puppet& p)
{
    p.tinted = true;
    if (!p.tint || !p.character)
    {
        return;
    }
    const std::size_t slots = tint_puppet(actor, p.look, *p.tint);
    if (slots == 0)
    {
        log_info("game", std::format("player {}'s character {} keeps its own colours", id, short_class_name(p.look)));
        return;
    }
    log_info("game", std::format("player {}'s top is now {:06X} ({} material slots)", id, *p.tint, slots));
}

UObject* PuppetManager::spawn_character(RC::Unreal::UWorld* world, Puppet& p, const core::Pose& pose)
{
    UObject* actor = m_spawner.spawn(world, p.look, pose);
    if (!actor)
    {
        return nullptr;
    }
    if (!p.collision.setup(actor))
    {
        log_warn("game", std::format("could not set up collision for '{}'; players walk through them", p.name));
    }
    else
    {
        log_info("game", std::format("'{}' blocks other players with {}", p.name,
                                     p.collision.on_mesh() ? "its body's shape" : "a capsule as wide as its body"));
    }
    // Without a controller the movement component would zero the velocity the animation reads.
    if (UObject* movement = field_object(actor, STR("CharacterMovement")))
    {
        set_component_tick(movement, false);
    }
    p.character = true;
    const auto capsule = pawn_capsule(actor);
    p.half_height = capsule ? capsule->half_height : 0.f;
    p.anim_base_speed = k_base_walk_speed.get(actor).value_or(0.f);
    p.speed = 0.f;
    p.running = false;
    p.walk_rate = -1.f;
    log_info("game", std::format("puppet walk cycle {:.0f} cm/s, player walks at {:.0f} cm/s", p.anim_base_speed,
                                 player_walk_speed()));
    return actor;
}

float PuppetManager::player_walk_speed()
{
    if (m_walk_speed < 0.f)
    {
        UObject* cdo =
            find_object_as<UObject>(STR("/Game/Blueprints/PlayerCharacter_BP.Default__PlayerCharacter_BP_C"));
        m_walk_speed = k_max_walk_speed.get(field_object(cdo, STR("CharacterMovement"))).value_or(0.f);
        if (m_walk_speed <= 0.f)
        {
            log_warn("game", "can't read the player's walk speed; puppets won't run");
        }
    }
    return m_walk_speed;
}

void PuppetManager::animate(UObject* actor, Puppet& p, const core::Pose& pose, double now)
{
    p.anim.write(actor, core::k_pose_anim_ground, 0); // on foot, walking
    const double dt = now - p.last_time;
    const bool have_last = p.last_time >= 0.0 && dt > 0.0;
    const core::Vec3 last = p.last_pos;
    p.last_pos = pose.pos;
    p.last_time = now;
    if (!have_last)
    {
        return;
    }
    // Horizontal only: the customer animation has no jump or fall, so a jump in place stays idle.
    const auto inv = static_cast<float>(1.0 / dt);
    const core::Vec3 vel{(pose.pos.x - last.x) * inv, (pose.pos.y - last.y) * inv, 0.f};
    UObject* movement = field_object(actor, STR("CharacterMovement"));
    set_velocity(movement, vel);

    const float alpha = std::min(1.f, static_cast<float>(dt) / k_speed_smoothing);
    p.speed += (std::sqrt(vel.x * vel.x + vel.y * vel.y) - p.speed) * alpha;
    const float walk = player_walk_speed();
    const bool running = walk > 0.f && p.speed > walk * (p.running ? k_run_exit : k_run_enter);
    if (running != p.running)
    {
        p.running = running;
        set_ground_type(actor, running ? k_ground_run : k_ground_walk);
    }
    // Play the walk cycle as fast as the player moves so the feet don't slide. The run keeps its own rate.
    float rate = -1.f;
    if (!running && p.speed > k_moving && p.anim_base_speed > 0.f)
    {
        rate = std::clamp(p.speed / p.anim_base_speed, k_min_walk_rate, k_max_walk_rate);
    }
    else if (running)
    {
        rate = 1.f;
    }
    if (rate >= 0.f && std::abs(rate - p.walk_rate) >= k_walk_rate_step)
    {
        p.walk_rate = rate;
        set_walk_rate(actor, rate);
    }
}

UObject* PuppetManager::spawn_cube(RC::Unreal::UWorld* world, const core::Pose& pose)
{
    if (!m_cube_resolved)
    {
        m_cube_resolved = true;
        m_cube_class = find_object_as<UClass>(STR("/Script/Engine.StaticMeshActor"));
        for (const auto* path : k_cube_meshes)
        {
            m_cube_mesh = find_object_as<UObject>(path);
            if (m_cube_mesh)
            {
                break;
            }
        }
        if (!m_cube_class || !m_cube_mesh)
        {
            log_error("game", "no puppet character and no engine mesh to fall back on; puppets disabled");
        }
    }
    if (!m_cube_class || !m_cube_mesh)
    {
        return nullptr;
    }
    const FVector loc(pose.pos.x, pose.pos.y, pose.pos.z);
    const FRotator rot(0.f, pose.rot.yaw, 0.f);
    AActor* actor = world->SpawnActor(static_cast<UClass*>(m_cube_class), &loc, &rot);
    if (!actor)
    {
        return nullptr;
    }
    actor->SetActorEnableCollision(false);
    actor->SetActorScale3D(FVector(0.5, 0.5, 1.8)); // roughly person-sized, centred on the capsule
    if (UObject* comp = field_object(actor, STR("StaticMeshComponent")))
    {
        FunctionCall mobility(comp, STR("SetMobility"));
        if (mobility.set<std::uint8_t>("NewMobility", 2)) // EComponentMobility::Movable
        {
            mobility.invoke();
        }
        FunctionCall mesh(comp, STR("SetStaticMesh"));
        if (mesh.set<UObject*>("NewMesh", m_cube_mesh))
        {
            mesh.invoke();
        }
    }
    return actor;
}

} // namespace gsscoop::game
