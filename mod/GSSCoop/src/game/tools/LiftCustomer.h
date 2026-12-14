#pragma once
// The "Garage customer on a lift" row. The game spawns a repair customer as usual; once its car drives
// towards the lift it picked, the car is put at the end of its road there, so the game's own arrival
// (GoToCarRepair_C:StartTask, then the lift's PutInCar and LoadLift) parks it on the lift. Nothing of the
// job is set by hand, so the task and the garage sync see a normal arrival (garage.md, "Host tools").
// Game thread only.
#include "ToolSet.h"

#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace gsscoop::game
{

class LiftCustomer
{
  public:
    ToolResult start(const ToolContext& ctx);
    // The result once the car is on its lift or the attempt gave up; nullopt while it waits.
    std::optional<ToolResult> update(const ToolContext& ctx);
    void forget();
    // The lifts with no car and no customer on the way, for the row.
    static int free_lifts();

  private:
    enum class Step
    {
        Idle,
        Spawned, // waiting for the new customer's car to drive towards its lift
        Moved,   // put at the end of its road; waiting for the game to park it
    };

    std::optional<ToolResult> find_customer(const ToolContext& ctx);
    std::optional<ToolResult> move_car(const ToolContext& ctx);
    std::optional<ToolResult> check_parked(const ToolContext& ctx);
    ToolResult give_up(std::string text);

    Step m_step{Step::Idle};
    double m_deadline{};
    std::vector<RC::Unreal::FWeakObjectPtr> m_before; // the customers there before the spawn
    RC::Unreal::FWeakObjectPtr m_pawn;
    RC::Unreal::FWeakObjectPtr m_car;
    RC::Unreal::FWeakObjectPtr m_lift;
    bool m_waiting_logged{};
};

} // namespace gsscoop::game
