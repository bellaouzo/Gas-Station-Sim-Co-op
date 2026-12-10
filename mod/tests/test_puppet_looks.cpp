#include "Check.h"
#include "core/sync/PuppetLookPick.h"

#include <set>
#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

const std::vector<std::string> k_usable{"A", "B", "C"};

} // namespace

TEST(puppet_look_skips_npc_classes)
{
    const std::set<std::string, std::less<>> npcs{"A", "C"};
    CHECK_EQ(pick_puppet_look(k_usable, npcs, 1), std::string("B"));
    CHECK_EQ(pick_puppet_look(k_usable, npcs, 2), std::string("B"));
}

TEST(puppet_look_is_picked_by_player_id)
{
    const std::set<std::string, std::less<>> npcs;
    CHECK_EQ(pick_puppet_look(k_usable, npcs, 1), std::string("A"));
    CHECK_EQ(pick_puppet_look(k_usable, npcs, 2), std::string("B"));
    CHECK_EQ(pick_puppet_look(k_usable, npcs, 4), std::string("A"));
}

TEST(puppet_look_falls_back_when_all_are_npcs)
{
    const std::set<std::string, std::less<>> npcs{"A", "B", "C"};
    CHECK_EQ(pick_puppet_look(k_usable, npcs, 2), std::string("B"));
    CHECK_EQ(pick_puppet_look({}, npcs, 2), std::string());
}
