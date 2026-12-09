#pragma once
#include <cstdint>
#include <string_view>
#include <vector>

namespace gsscoop::game
{

class HookRegistry;

// Skips host-only game logic (spawning, money, RNG) while set_active(true).
class ClientAuthority
{
  public:
    void install(HookRegistry& hooks);
    void set_active(bool active);
    bool active() const { return m_active; }

  private:
    struct Rule
    {
        std::string_view path;
        std::string_view what;
        std::string_view ai_param;
        std::uint64_t blocked{};
    };

    bool on_call(Rule& rule);

    std::vector<Rule> m_rules;
    bool m_active{};
};

} // namespace gsscoop::game
