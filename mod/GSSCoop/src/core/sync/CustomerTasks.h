#pragma once
// What each host customer is doing (docs/systems/customers.md, "Customer tasks"). The host records what
// it read and learns which changes to send; a client mirrors the messages and answers who is where.
#include "core/protocol/CustomerMessages.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

enum class CustomerStage : std::uint8_t
{
    Other,
    Travelling, // driving in, or going home
    Waiting,    // relaxing or waiting near the station
    Shopping,   // taking products from shelves
    Paying,     // queueing at or standing at the register
    Fueling,    // at a pump
    Service,    // car wash, repair
};

// From the task class name, e.g. "TakeSoftDrink_C" is Shopping.
CustomerStage stage_of(std::string_view task);
const char* stage_name(CustomerStage stage);

class CustomerTasks
{
  public:
    // Host: records what was read; true if it differs from the last one sent for that customer.
    bool observe(const CustomerTaskMsg& now);
    // Client: the host's message.
    void apply(const CustomerTaskMsg& msg) { observe(msg); }

    void forget(NetId id);
    void clear();

    const CustomerTaskMsg* find(NetId id) const;
    // Every customer's current task, for a joining player.
    std::vector<CustomerTaskMsg> snapshot() const;
    // Customers whose task targets this station, the one that got there first first.
    std::vector<NetId> at(NetId station) const;
    // Customers whose current task is in this stage.
    std::size_t count(CustomerStage stage) const;
    // Only the ones that reached their station, as the game's HUD lines count them.
    std::size_t count_arrived(CustomerStage stage) const;
    // Customers whose current task is this class ("GoToCarWash_C").
    std::size_t count_task(std::string_view task) const;
    std::vector<NetId> with_task(std::string_view task) const;
    // Goes up whenever a task is added, changed or forgotten, so a reader can tell whether to count again.
    std::uint64_t revision() const { return m_revision; }

  private:
    struct Entry
    {
        CustomerTaskMsg task;
        std::uint64_t since{}; // when it took its current task and target
    };

    std::map<NetId, Entry> m_tasks;
    std::uint64_t m_clock{};
    std::uint64_t m_revision{};
};

} // namespace gsscoop::core
