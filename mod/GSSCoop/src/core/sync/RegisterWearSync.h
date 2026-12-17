#pragma once
// Register wear (docs/systems/maintenance.md, "Implemented: register wear"). The host owns every
// register's durability; a client reports what its own game changed as deltas and copies the host's value.
#include "core/protocol/MaterialParams.h"
#include "core/Types.h"

#include <map>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace gsscoop::core
{

struct RegisterWear
{
    float current{};
    float max{};
    bool critical{};
};

bool same_wear(const RegisterWear& a, const RegisterWear& b);

// The durability a client's delta asks for, kept between 0 and the maximum (no upper bound without one).
float wear_target(float current, float delta, float max);

// False for parameters that move the belt (speed, panning, offsets, time) rather than show its dirt; those
// stay local.
bool dirt_param(std::string_view name);
MaterialLook dirt_only(MaterialLook look);

class RegisterWearSync
{
  public:
    static constexpr float k_step = 0.001f;

    void clear();

    // Host: the registers whose wear is not the one last sent, which now count as sent.
    std::vector<std::pair<NetId, RegisterWear>> changed(const std::map<NetId, RegisterWear>& now);
    void resend(NetId station) { m_sent.erase(station); }

    // Client: the host's value arrived.
    void on_host(NetId station, const RegisterWear& wear);
    std::optional<RegisterWear> host_wear(NetId station) const;
    // Client: a reading of its own register. Returns what its game changed since the last known value.
    // Nothing is reported for a register the host hasn't sent yet; that reading only sets the baseline.
    std::optional<float> observe(NetId station, float current, double now);
    // Client: the host's value when the local one differs from it and this game changed nothing for hold
    // seconds, so a scan or sponge in progress isn't pulled back by an answer that is still on its way.
    std::optional<RegisterWear> due(NetId station, const RegisterWear& local, double now, double hold) const;
    // Client: this game changed the register within the last hold seconds, so due() gives nothing yet.
    bool holding(NetId station, double now, double hold) const;
    // Client: the mod set the register itself; the next reading compares against this.
    void applied(NetId station, float current);

  private:
    struct Local
    {
        std::optional<float> known;
        std::optional<double> changed_at;
    };

    std::map<NetId, RegisterWear> m_sent;
    std::map<NetId, RegisterWear> m_host;
    std::map<NetId, Local> m_local;
};

} // namespace gsscoop::core
