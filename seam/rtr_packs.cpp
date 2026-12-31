// SPDX-License-Identifier: GPL-3.0-or-later
// The item packs' rules (seam/rtr_packs.h).
#include "rtr_packs.h"

#include "types.h"

#include "pso/item/ItemType.h"
#include "pso/item/TItem.h"
#include "pso/network/TLobby.h"
#include "pso/network/client_id.h"
#include "pso/player/PlayerSlots.h"
#include "pso/player/TObjPlayer.h"
#include "pso/player/TPlyItem.h"
#include "pso/quest/QuestStoryFlags.h"
#include "pso/system/Difficulty.h"
#include "pso/system/scene/OfflineGameScene.h"
#include "pso/ui/frontend/TAdSinglePlyChrSelectGC.h"

namespace {

constexpr s32 normal = 0;
constexpr s32 pack_flags[] = {0x3F0, 0x3F1, 0x3F2};
constexpr int packs = 3;
constexpr int pack_group = 0x11;
constexpr int first_pack_index = 3;
constexpr int items_per_pack = 5;
constexpr s32 last_main_character = 3; // the selections past it are temporary characters

const TObjPlayer* local_player() {
    if (local_client_id < 0 || local_client_id >= CLIENT_SLOT_COUNT)
        return nullptr;
    return player_slot_table[local_client_id];
}

} // namespace

int rtr_list_room = rtr_console_items;

// The console release's test: one view, no server, and one of the card's own characters.
bool rtr_packs_count(void) {
    return split_screen_view_count == 1 && TLobby::protocol_instance == nullptr &&
           TAdSinglePlyChrSelectGC::selection_index >= 0 &&
           TAdSinglePlyChrSelectGC::selection_index <= last_main_character;
}

int rtr_pack_tier(void) {
    int tier = 0;
    while (tier < packs && get_story_flag_in_bank(normal, pack_flags[tier]) == 1)
        ++tier;
    return tier;
}

int rtr_pack_capacity_of(const TPlyItem* inventory) {
    const TObjPlayer* const player = local_player();
    if (inventory == nullptr || player == nullptr || player->inventory_objects != inventory || !rtr_packs_count())
        return rtr_console_items;
    return rtr_console_items + items_per_pack * rtr_pack_tier();
}

int rtr_pack_capacity(void) {
    const TObjPlayer* const player = local_player();
    return player == nullptr ? rtr_console_items : rtr_pack_capacity_of(player->inventory_objects);
}

int rtr_pack_item(const TItem* item) {
    if (item == nullptr || item->item_type != ITEM_TYPE_TOOL || item->item_group != pack_group)
        return 0;
    const int pack = item->item_index - first_pack_index + 1;
    return pack >= 1 && pack <= packs ? pack : 0;
}

bool rtr_pack_usable(TObjPlayer* player, int pack) {
    return player != nullptr && player == local_player() && rtr_packs_count() && pack <= packs &&
           pack == rtr_pack_tier() + 1;
}

void rtr_pack_use(int pack) {
    if (pack >= 1 && pack <= packs)
        set_story_flag_in_bank(normal, pack_flags[pack - 1]);
}
