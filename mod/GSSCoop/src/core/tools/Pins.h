#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

// Pinned row ids in the order they were pinned, saved one per line.
class Pins
{
  public:
    static Pins from_text(std::string_view text);
    std::string to_text() const;

    bool has(std::string_view id) const;
    void toggle(const std::string& id);
    const std::vector<std::string>& ids() const { return m_ids; }

  private:
    std::vector<std::string> m_ids;
};

} // namespace gsscoop::core
