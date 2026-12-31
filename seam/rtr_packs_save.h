// SPDX-License-Identifier: GPL-3.0-or-later
// Items 31 to 45 in the save, where Return to Ragol's console release keeps them: in the PSO_CHARACTER card file,
// behind the game's own data, one record for each of the card's four characters. The records are part of the same file
// as the first 30 items and are written with them, so the two are always of the same save, and a card moves between the
// console and the port with everything on it. The records are the console's bytes everywhere, also in the port's
// memory.
//
// The rules are the console release's (asm/hooks of return-to-ragol). A record counts only while its creation time is
// its character's. A save writes a character's record only when this session's load of the character gave its items to
// the inventory, so a session that plays with 30 items (split screen, online) leaves it as it is.
#ifndef RTR_PACKS_SAVE_H
#define RTR_PACKS_SAVE_H

#include <stddef.h>

class TObjPlayer;
class TPlyInventoryItem;
class TPlyItem;

constexpr size_t rtr_records_offset = 0x13600; // in the card file, its header included
constexpr size_t rtr_record_size = 0x1C0;
constexpr int rtr_record_slots = 4;
constexpr int rtr_record_items = 15;

// The records of the card file the game has loaded: the main card's, and the second card's for the split screen's
// import. A file too short to hold them has none, and is not written.
enum rtr_card { RTR_CARD_MAIN, RTR_CARD_SECOND };
void rtr_records_load(rtr_card card, const unsigned char* file, size_t size);
void rtr_records_store(rtr_card card, unsigned char* file, size_t size);

// One character's record from a card file to another, as the character is copied: whatever the slot held before goes.
void rtr_record_copy(const unsigned char* from, size_t from_size, int from_slot, unsigned char* to, size_t to_size,
                     int to_slot);

// The selected character's items were wiped: its record goes with them.
void rtr_record_forget(void);

// The items past the 30th of the player whose inventory is being made, with new item ids, into 15 rows. 0 for anyone
// but the local player, and where the packs do not count.
int rtr_record_import(TObjPlayer* player, TPlyInventoryItem* rows);

// Around the walk that writes an inventory's rows: the row for item `index` (30 to 44), or null where it is left out,
// and at the end the count of rows the game itself is told, at most 30.
void rtr_record_export_begin(const TPlyItem* inventory);
TPlyInventoryItem* rtr_record_export_row(int index);
int rtr_record_export_end(int items);

#endif
