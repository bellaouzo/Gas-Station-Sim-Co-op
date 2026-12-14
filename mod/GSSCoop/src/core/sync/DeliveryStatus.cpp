#include "DeliveryStatus.h"

#include "core/protocol/CustomerMessages.h"

namespace gsscoop::core
{

const DeliveryVehicle* delivery_vehicle(std::string_view vehicle_class)
{
    if (const auto dot = vehicle_class.rfind('.'); dot != std::string_view::npos)
    {
        vehicle_class.remove_prefix(dot + 1);
    }
    for (const auto& v : k_delivery_vehicles)
    {
        if (vehicle_class == v.vehicle_class)
        {
            return &v;
        }
    }
    return nullptr;
}

std::uint8_t coming_kinds(std::uint8_t queued, const DeliveryClient& trucks, const CustomerRoster& roster,
                          const CustomerTasks& tasks)
{
    std::uint8_t out = queued & k_coming_kinds;
    for (const auto& [id, state] : trucks.trucks())
    {
        if (!state.cargo.empty())
        {
            out |= k_coming_products;
        }
    }
    for (const auto& [id, spawn] : roster.all())
    {
        const DeliveryVehicle* v = delivery_vehicle(spawn.vehicle_class);
        if (!v || v->bit == k_coming_products)
        {
            continue; // products trucks go by their cargo above
        }
        const CustomerTaskMsg* task = tasks.find(id);
        if (!task || task->task == v->task)
        {
            out |= v->bit;
        }
    }
    return out;
}

std::string queue_text(std::uint8_t queued)
{
    std::string out;
    for (const auto& v : k_delivery_vehicles)
    {
        out += out.empty() ? "" : ", ";
        out += v.what;
        out += queued & v.bit ? " queued" : " not queued";
    }
    return out;
}

std::uint8_t ComingHold::update(std::uint8_t wanted, double now)
{
    std::uint8_t out = 0;
    for (std::size_t i = 0; i < k_delivery_vehicles.size(); ++i)
    {
        const std::uint8_t bit = k_delivery_vehicles[i].bit;
        if (wanted & bit)
        {
            m_until[i] = now + k_hold;
        }
        if (now < m_until[i])
        {
            out |= bit;
        }
    }
    return out;
}

} // namespace gsscoop::core
