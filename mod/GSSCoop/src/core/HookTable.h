#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

using HookId = std::uint32_t;

enum class HookState
{
    Pending,  // Blueprint functions only exist once their map has loaded, so these are retried
    Active,
    Unsupported,
};

struct HookPath
{
    std::string owner;
    std::string function;
};
std::optional<HookPath> parse_hook_path(std::string_view path);

class HookTable
{
  public:
    explicit HookTable(double retry_seconds = 2.0) : m_retry_seconds(retry_seconds) {}

    HookId add(std::string path, std::string system);

    std::size_t size() const { return m_hooks.size(); }
    std::size_t count(HookState state) const;
    HookState state(HookId id) const { return m_hooks.at(id).state; }
    const std::string& path(HookId id) const { return m_hooks.at(id).path; }
    const std::string& system(HookId id) const { return m_hooks.at(id).system; }

    std::vector<HookId> due(double now) const;

    void resolved(HookId id);
    // These return true only the first time, so each problem is logged once.
    bool missing(HookId id, double now);
    bool unsupported(HookId id);
    void lost(HookId id, double now);

  private:
    struct Hook
    {
        std::string path;
        std::string system;
        HookState state{HookState::Pending};
        double next_try{};
        bool missing_logged{};
        bool unsupported_logged{};
    };

    double m_retry_seconds;
    std::vector<Hook> m_hooks;
};

} // namespace gsscoop::core
