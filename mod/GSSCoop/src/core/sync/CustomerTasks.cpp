#include "CustomerTasks.h"

#include <algorithm>
#include <utility>

namespace gsscoop::core
{
namespace
{

struct StageRule
{
    std::string_view task;
    CustomerStage stage;
};

// Exact names first; anything else named Take* is a shopping task (TakeFood_C, DLC_Airstrip_TakeHat_C, ...).
constexpr StageRule k_rules[] = {
    {"GoToHome_C", CustomerStage::Travelling},
    {"GoToCash_C", CustomerStage::Paying},
    {"TakeFuel_C", CustomerStage::Fueling},
    {"GoRelaxCustomer_C", CustomerStage::Waiting},
    {"GoToLotteryRelax_C", CustomerStage::Waiting},
    {"GoToIceCreamRelax_C", CustomerStage::Waiting},
    {"Wait_C", CustomerStage::Waiting},
    {"GoToCarWash_C", CustomerStage::Service},
    {"GoToCarRepair_C", CustomerStage::Service},
    {"TakeToilet_C", CustomerStage::Other},
};

} // namespace

CustomerStage stage_of(std::string_view task)
{
    for (const auto& rule : k_rules)
    {
        if (task == rule.task)
        {
            return rule.stage;
        }
    }
    return task.find("Take") != std::string_view::npos ? CustomerStage::Shopping : CustomerStage::Other;
}

const char* stage_name(CustomerStage stage)
{
    switch (stage)
    {
    case CustomerStage::Travelling:
        return "travelling";
    case CustomerStage::Waiting:
        return "waiting";
    case CustomerStage::Shopping:
        return "shopping";
    case CustomerStage::Paying:
        return "paying";
    case CustomerStage::Fueling:
        return "fueling";
    case CustomerStage::Service:
        return "service";
    case CustomerStage::Other:
        break;
    }
    return "other";
}

bool CustomerTasks::observe(const CustomerTaskMsg& now)
{
    if (now.id == k_no_entity)
    {
        return false;
    }
    const auto it = m_tasks.find(now.id);
    if (it == m_tasks.end())
    {
        m_tasks.emplace(now.id, Entry{now, ++m_clock});
        ++m_revision;
        return true;
    }
    CustomerTaskMsg& old = it->second.task;
    if (old.task == now.task && old.target == now.target && old.assistant == now.assistant &&
        old.result == now.result && old.fuel == now.fuel && old.arrived == now.arrived)
    {
        return false;
    }
    if (old.task != now.task || old.target != now.target)
    {
        it->second.since = ++m_clock; // a new place in the queue
    }
    old = now;
    ++m_revision;
    return true;
}

void CustomerTasks::forget(NetId id)
{
    m_revision += m_tasks.erase(id);
}

void CustomerTasks::clear()
{
    m_revision += m_tasks.empty() ? 0 : 1;
    m_tasks.clear();
}

const CustomerTaskMsg* CustomerTasks::find(NetId id) const
{
    const auto it = m_tasks.find(id);
    return it == m_tasks.end() ? nullptr : &it->second.task;
}

std::vector<CustomerTaskMsg> CustomerTasks::snapshot() const
{
    std::vector<CustomerTaskMsg> out;
    out.reserve(m_tasks.size());
    for (const auto& [id, entry] : m_tasks)
    {
        out.push_back(entry.task);
    }
    return out;
}

std::size_t CustomerTasks::count(CustomerStage stage) const
{
    return static_cast<std::size_t>(std::count_if(m_tasks.begin(), m_tasks.end(), [stage](const auto& entry) {
        return stage_of(entry.second.task.task) == stage;
    }));
}

std::size_t CustomerTasks::count_arrived(CustomerStage stage) const
{
    return static_cast<std::size_t>(std::count_if(m_tasks.begin(), m_tasks.end(), [stage](const auto& entry) {
        return entry.second.task.arrived && stage_of(entry.second.task.task) == stage;
    }));
}

std::size_t CustomerTasks::count_task(std::string_view task) const
{
    return static_cast<std::size_t>(std::count_if(
        m_tasks.begin(), m_tasks.end(), [task](const auto& entry) { return entry.second.task.task == task; }));
}

std::vector<NetId> CustomerTasks::with_task(std::string_view task) const
{
    std::vector<NetId> ids;
    for (const auto& [id, entry] : m_tasks)
    {
        if (entry.task.task == task)
        {
            ids.push_back(id);
        }
    }
    return ids;
}

std::vector<NetId> CustomerTasks::at(NetId station) const
{
    std::vector<std::pair<std::uint64_t, NetId>> found;
    for (const auto& [id, entry] : m_tasks)
    {
        if (station != k_no_entity && entry.task.target == station)
        {
            found.emplace_back(entry.since, id);
        }
    }
    std::sort(found.begin(), found.end());
    std::vector<NetId> ids;
    ids.reserve(found.size());
    for (const auto& [since, id] : found)
    {
        ids.push_back(id);
    }
    return ids;
}

} // namespace gsscoop::core
