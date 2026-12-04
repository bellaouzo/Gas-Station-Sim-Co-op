#pragma once
// The game's in-memory save slot list (UGSSGameInstance.SaveSlots). The game reads SaveSlots.sav once at
// startup and Continue picks from that copy, so whenever the files change under it the copy has to be
// read again. Game thread only.
#include "platform/SaveBackups.h"

#include <string>
#include <vector>

namespace gsscoop::game
{

// Reads SaveSlots.sav again and puts it in place of the game's copy. False if it couldn't.
bool reload_slot_list();
// The rows of the game's copy; empty if there is none or its layout is not the expected one.
std::vector<platform::SlotRow> read_slot_list();
// The slot Continue and F9 would load now (GSSGameInstance:GetLastSaveGame); empty if unknown.
std::string continue_slot();

} // namespace gsscoop::game
