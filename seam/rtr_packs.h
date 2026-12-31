// SPDX-License-Identifier: GPL-3.0-or-later
// Return to Ragol's item packs: Rico's Blessing, Elly's Grace and Soul of Heathcliff raise a character's Item Pack from
// 30 to 35, 40 and 45 items, once each and in that order. What a character has used is kept in three of the game's own
// story flags of the Normal difficulty, which its save already carries. The rules are the console release's
// (asm/lib.s of return-to-ragol), and like there they count only in the offline game for one player.
#ifndef RTR_PACKS_H
#define RTR_PACKS_H

class TItem;
class TObjPlayer;
class TPlyItem;

constexpr int rtr_console_items = 30; // what the game's own lists and its save hold
constexpr int rtr_most_items = 45;

// The packs the character has used, 0 to 3: the flags in order, up to the first that is clear.
int rtr_pack_tier(void);
// Whether the packs count now: the offline game for one player, with one of the card's own four characters.
bool rtr_packs_count(void);
// The items an inventory may hold: 30 and 5 for each pack used when it is the local player's in the offline game for
// one player, otherwise 30.
int rtr_pack_capacity_of(const TPlyItem* inventory);
// The same for the local player's inventory.
int rtr_pack_capacity(void);
// Which pack an item is, 1 to 3, or 0 for any other item.
int rtr_pack_item(const TItem* item);
// Whether this player may use this pack now: only the next in order, and only where the packs count.
bool rtr_pack_usable(TObjPlayer* player, int pack);
// Marks the pack as used.
void rtr_pack_use(int pack);

// How many items the walks that fill a caller's list may write. The game's lists hold 30, so that is the limit unless
// a list that holds more raises it for its own walk.
extern int rtr_list_room;

#endif
