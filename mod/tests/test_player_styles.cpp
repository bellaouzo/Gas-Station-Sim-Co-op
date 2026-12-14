#include "Check.h"
#include "core/sync/PlayerStyles.h"

#include <set>
#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

std::uint8_t colour_of(const std::vector<PlayerStyle>& styles, PlayerId id)
{
    for (const auto& s : styles)
    {
        if (s.id == id)
        {
            return s.colour;
        }
    }
    return k_style_auto;
}

} // namespace

TEST(player_style_names_round_trip)
{
    for (std::uint8_t c = 0; c <= k_colour_count; ++c)
    {
        CHECK(colour_from_name(colour_name(c)) == c);
    }
    for (std::uint8_t b = 0; b <= k_body_count; ++b)
    {
        CHECK(body_from_name(body_name(b)) == b);
    }
    CHECK(colour_from_name(" blue ") == std::uint8_t{2});
    CHECK(colour_from_name("") == k_style_auto);
    CHECK(body_from_name("TSHIRT") == std::uint8_t{2});
    CHECK(!colour_from_name("Magenta").has_value());
    CHECK(!body_from_name("Robot").has_value());
}

TEST(player_style_out_of_range_is_auto)
{
    CHECK_EQ(std::string(colour_name(k_colour_count + 1)), std::string("Auto"));
    CHECK_EQ(std::string(body_class(0)), std::string());
    CHECK_EQ(std::string(body_class(k_body_count + 1)), std::string());
    CHECK(!colour_rgb(0).has_value());
    CHECK(!colour_rgb(k_colour_count + 1).has_value());
    CHECK(colour_rgb(1) == std::uint32_t{0xF88F14});
    CHECK(!valid_colour(k_colour_count + 1) && valid_colour(0) && !valid_body(k_body_count + 1));
}

TEST(player_style_defaults_keep_the_old_colours_by_id)
{
    CHECK_EQ(default_colour(1), std::uint8_t{1});
    CHECK_EQ(default_colour(2), std::uint8_t{2});
    CHECK_EQ(default_colour(4), std::uint8_t{4});
    CHECK_EQ(default_colour(9), std::uint8_t{1});
    CHECK_EQ(default_colour(0), std::uint8_t{1});
}

TEST(player_style_free_colour_skips_taken_ones)
{
    CHECK_EQ(pick_free_colour(2, {}), std::uint8_t{2});
    CHECK_EQ(pick_free_colour(2, {2}), std::uint8_t{3});
    CHECK_EQ(pick_free_colour(2, {2, 3, 4, 5, 6, 7, 8}), std::uint8_t{1});
    CHECK_EQ(pick_free_colour(3, {1, 2, 3, 4, 5, 6, 7, 8}), std::uint8_t{3});
}

TEST(player_style_menus_cycle_through_auto)
{
    CHECK_EQ(next_colour(k_style_auto), std::uint8_t{1});
    CHECK_EQ(next_colour(k_colour_count), k_style_auto);
    CHECK_EQ(next_body(2), std::uint8_t{3});
    CHECK_EQ(next_body(k_body_count), k_style_auto);
    CHECK_EQ(next_body(200), k_style_auto);
}

TEST(player_style_book_gives_auto_players_their_own_colour)
{
    StyleBook book;
    book.choose(1, k_style_auto, k_style_auto);
    book.choose(2, k_style_auto, 3);
    book.choose(3, k_style_auto, k_style_auto);
    const auto styles = book.settle();
    CHECK_EQ(styles.size(), std::size_t{3});
    CHECK_EQ(colour_of(styles, 1), std::uint8_t{1});
    CHECK_EQ(colour_of(styles, 2), std::uint8_t{2});
    CHECK_EQ(colour_of(styles, 3), std::uint8_t{3});
    CHECK_EQ(styles[1].body, std::uint8_t{3});
}

TEST(player_style_book_moves_auto_off_a_chosen_colour)
{
    StyleBook book;
    book.choose(1, k_style_auto, k_style_auto);
    book.choose(2, 1, k_style_auto); // the client takes the host's orange
    const auto styles = book.settle();
    CHECK_EQ(colour_of(styles, 2), std::uint8_t{1});
    CHECK_EQ(colour_of(styles, 1), std::uint8_t{2});
    std::set<std::uint8_t> seen;
    for (const auto& s : styles)
    {
        CHECK(seen.insert(s.colour).second);
        CHECK(s.colour != k_style_auto);
    }
}

TEST(player_style_book_keeps_two_chosen_alike)
{
    StyleBook book;
    book.choose(1, 4, k_style_auto);
    book.choose(2, 4, k_style_auto);
    book.choose(3, k_style_auto, k_style_auto);
    const auto styles = book.settle();
    CHECK_EQ(colour_of(styles, 1), std::uint8_t{4});
    CHECK_EQ(colour_of(styles, 2), std::uint8_t{4});
    CHECK_EQ(colour_of(styles, 3), std::uint8_t{3});
}

TEST(player_style_book_cleans_bad_values_and_leavers)
{
    StyleBook book;
    book.choose(k_no_player, 2, 2);
    book.choose(2, 99, 99);
    CHECK_EQ(book.size(), std::size_t{1});
    auto styles = book.settle();
    CHECK_EQ(styles[0].colour, std::uint8_t{2});
    CHECK_EQ(styles[0].body, k_style_auto);
    book.choose(2, 5, 1); // a change replaces the choice
    CHECK_EQ(book.settle()[0].colour, std::uint8_t{5});
    book.remove(2);
    CHECK(book.settle().empty() && !book.has(2));
}

TEST(player_style_messages_check_their_values)
{
    CHECK((StyleChoiceMsg{k_colour_count, k_body_count}.valid()));
    CHECK(!(StyleChoiceMsg{k_colour_count + 1, 0}.valid()));
    CHECK(!(StyleChoiceMsg{0, k_body_count + 1}.valid()));
    CHECK((PlayerStylesMsg{{PlayerStyle{1, 1, 0}}}.valid()));
    CHECK(!(PlayerStylesMsg{{PlayerStyle{1, k_style_auto, 0}}}.valid()));
    CHECK(!(PlayerStylesMsg{{PlayerStyle{k_no_player, 1, 0}}}.valid()));
    std::vector<PlayerStyle> many(k_max_players + 1, PlayerStyle{1, 1, 0});
    CHECK(!PlayerStylesMsg{many}.valid());
}

TEST(player_style_settled_book_is_a_valid_message)
{
    StyleBook book;
    for (PlayerId id = 1; id <= k_max_players; ++id)
    {
        book.choose(id, id == 2 ? 3 : k_style_auto, id);
    }
    CHECK((PlayerStylesMsg{book.settle()}.valid()));
}
