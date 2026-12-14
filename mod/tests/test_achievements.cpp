#include "Check.h"
#include "core/sync/Achievements.h"

#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

DecorationRow row(const char* map, bool owned, std::uint8_t type = 1, bool interactable = false, bool dlc = true)
{
    return DecorationRow{map, type, interactable, dlc, owned};
}

bool has(const std::vector<std::string>& names, const char* name)
{
    for (const auto& n : names)
    {
        if (n == name)
        {
            return true;
        }
    }
    return false;
}

} // namespace

TEST(achievement_names)
{
    CHECK(is_achievement("GSS_ACH_47_UPGRADE_STATION_01"));
    CHECK(!is_achievement(""));
    CHECK(!is_achievement("None"));
}

TEST(achievement_campers)
{
    CHECK(camper_achievement("Caravan_01") == std::string("GSS_ACH_42_CARAVAN_01"));
    CHECK(camper_achievement("Caravan_03") == std::string("GSS_ACH_43_CARAVAN_02"));
    CHECK(camper_achievement("Caravan_05") == std::string("GSS_ACH_44_CARAVAN_03"));
    CHECK(!camper_achievement("Caravan_02"));
    CHECK(!camper_achievement(""));
}

TEST(achievement_basketball)
{
    const std::vector<DecorationRow> rows{row("Decoration_Basketball", false), row("Decoration_Bench", false)};
    const auto got = decoration_achievements("Decoration_Basketball", rows);
    CHECK(has(got, "GSS_ACH_92_BASKETBALL"));
    CHECK(!has(got, "GSS_TW_ACH_LOVER_OF_OCEAN_ART"));
}

TEST(achievement_every_decoration_counts_the_bought_one)
{
    const std::vector<DecorationRow> rows{row("A", true), row("B", false), row("C", true)};
    CHECK(has(decoration_achievements("B", rows), "GSS_TW_ACH_LOVER_OF_OCEAN_ART"));
    CHECK(!has(decoration_achievements("D", rows), "GSS_TW_ACH_LOVER_OF_OCEAN_ART"));
    CHECK(!has(decoration_achievements("B", rows), "GSS_ACH_92_BASKETBALL"));
}

TEST(achievement_every_decoration_skips_other_rows)
{
    // Features, interactive decorations and rows of a DLC that isn't on don't count.
    const std::vector<DecorationRow> rows{row("A", true), row("Feature", false, 0), row("Interactive", false, 1, true),
                                          row("Dlc", false, 1, false, false)};
    CHECK(has(decoration_achievements("X", rows), "GSS_TW_ACH_LOVER_OF_OCEAN_ART"));
}

TEST(achievement_every_decoration_with_none_counted)
{
    // The game compares two zero counts and calls it anyway.
    CHECK(has(decoration_achievements("X", {}), "GSS_TW_ACH_LOVER_OF_OCEAN_ART"));
}

TEST(achievement_ledger_once)
{
    AchievementLedger ledger;
    CHECK(ledger.first("A"));
    CHECK(!ledger.first("A"));
    CHECK(ledger.granted("A"));
    CHECK(ledger.first("B"));
    ledger.clear();
    CHECK(!ledger.granted("A"));
    CHECK(ledger.first("A"));
}
