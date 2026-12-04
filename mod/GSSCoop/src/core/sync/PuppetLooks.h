#pragma once
// Which character a remote player is shown as. A player should never look like an NPC.
#include "core/Types.h"

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace gsscoop::core
{

// usable: the candidate classes that load, in a fixed order. npc_classes: every class the game can spawn
// as an NPC. A player gets a usable look no NPC has, picked by id so every machine agrees. If every usable
// look is also an NPC's it falls back to all of them. Empty when nothing is usable.
std::string pick_puppet_look(const std::vector<std::string>& usable,
                             const std::set<std::string, std::less<>>& npc_classes, PlayerId id);

} // namespace gsscoop::core
