#pragma once
// Text sizes kept across frames; most strings repeat every frame.
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace gsscoop::core
{

struct TextSize
{
    float w{}, h{};
};

class TextSizeCache
{
  public:
    // True when every size was dropped: the scale or the window size changed, or a refresh was due.
    // The engine can report wrong sizes while the game is still loading, and a size cached then stays
    // wrong until something drops it, so refreshes come often at first and then every k_max_refresh.
    bool begin_frame(float ui, int view_w, int view_h, double now);

    std::optional<TextSize> find(std::string_view text, float px) const;
    // Returns the size before the last refresh when it differs from this one. An empty size for a
    // non-empty text isn't kept, so it is measured again next frame.
    std::optional<TextSize> store(std::string_view text, float px, TextSize size);
    std::size_t size() const { return m_sizes.size(); }

    static constexpr double k_first_refresh = 0.5;
    static constexpr double k_max_refresh = 30.0;
    static constexpr std::size_t k_max_entries = 1024;

  private:
    using Key = std::pair<std::string, float>;
    using KeyView = std::pair<std::string_view, float>;
    // Lets find() look a text up without copying it into a key.
    struct KeyLess
    {
        using is_transparent = void;

        template <class A, class B> bool operator()(const A& a, const B& b) const
        {
            const std::string_view x = a.first, y = b.first;
            return x != y ? x < y : a.second < b.second;
        }
    };
    using Map = std::map<Key, TextSize, KeyLess>;

    void drop(double now, bool restart);

    Map m_sizes;
    Map m_before; // from before the last refresh, to spot sizes that changed
    float m_ui{};
    int m_view_w{}, m_view_h{};
    double m_next_refresh{-1.0};
    double m_refresh_gap{k_first_refresh};
};

} // namespace gsscoop::core
