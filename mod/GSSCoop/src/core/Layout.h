#pragma once
// What the mod assumes about the game's memory layout, compared with what the engine reports, as text
// for one log line. No engine types here, so the checks run in the unit tests.
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gsscoop::core
{

struct FieldLayout
{
    std::size_t offset;
    std::size_t size;
};

// Each returns empty when the game matches.
std::string size_problem(std::string_view owner, std::string_view name, std::size_t want,
                         std::optional<std::size_t> found);
std::string stride_problem(std::string_view owner, std::string_view name, std::size_t want, std::size_t found);
std::string field_problem(std::string_view entry, std::string_view name, FieldLayout want,
                          std::optional<FieldLayout> found);

// The problems of one feature, reported together.
class LayoutReport
{
  public:
    explicit LayoutReport(std::string feature) : m_feature(std::move(feature)) {}

    void add(std::string problem);
    bool ok() const { return m_problems.empty(); }
    const std::vector<std::string>& problems() const { return m_problems; }
    std::string line() const;

  private:
    std::string m_feature;
    std::vector<std::string> m_problems;
};

} // namespace gsscoop::core
