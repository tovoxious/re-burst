// SPDX-License-Identifier: GPL-3.0-or-later
// The rules of Return to Ragol's item packs (seam/rtr_packs.cpp, preburst_rtr_packs), on the game's own story flags and
// stand-ins for the local player and its inventory. The packs in the running game: --rtr-packs-check
// (seam/rtr_packs_check.cpp).
#include "rtr_packs.h"
#include "types.h"

#include "pso/item/TItem.h"
#include "pso/network/TLobby.h"
#include "pso/network/client_id.h"
#include "pso/player/LocalClientId.h"
#include "pso/player/PlayerSlots.h"
#include "pso/player/TObjPlayer.h"
#include "pso/player/TPlyItem.h"
#include "pso/quest/QuestStoryFlags.h"
#include "pso/system/scene/OfflineGameScene.h"
#include "pso/ui/frontend/TAdSinglePlyChrSelectGC.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_rtr_packs.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

int tier_with(std::initializer_list<int> flags, int difficulty = 0) {
    clear_all_story_flags();
    for (const int flag : flags)
        set_story_flag_in_bank(difficulty, flag);
    return rtr_pack_tier();
}

// Never constructed: the rules only read these members.
alignas(16) unsigned char player_storage[sizeof(TObjPlayer)];
alignas(16) unsigned char inventory_storage[sizeof(TPlyItem)];
alignas(16) unsigned char other_storage[sizeof(TPlyItem)];
alignas(16) unsigned char item_storage[sizeof(TItem)];

int pack_of(int type, int group, int index) {
    TItem* const item = reinterpret_cast<TItem*>(item_storage);
    item->item_type = static_cast<u8>(type);
    item->item_group = static_cast<u8>(group);
    item->item_index = static_cast<u8>(index);
    return rtr_pack_item(item);
}

} // namespace

int preburst_check_rtr_packs() {
    CHECK(tier_with({}) == 0);
    CHECK(tier_with({0x3F0}) == 1);
    CHECK(tier_with({0x3F0, 0x3F1}) == 2);
    CHECK(tier_with({0x3F0, 0x3F1, 0x3F2}) == 3);
    CHECK(tier_with({0x3F1}) == 0); // out of order counts for nothing
    CHECK(tier_with({0x3F0, 0x3F2}) == 1);
    CHECK(tier_with({0x3F0}, 3) == 0); // only Normal's flags count
    // The console release's own bits, so its saves mean the same here.
    clear_all_story_flags();
    quest_story_flags_by_difficulty[0][0x7E] = 0xC0;
    CHECK(rtr_pack_tier() == 2);
    clear_all_story_flags();
    for (int pack = 1; pack <= 3; ++pack) {
        rtr_pack_use(pack);
        CHECK(rtr_pack_tier() == pack);
    }
    CHECK(quest_story_flags_by_difficulty[0][0x7E] == 0xE0);
    rtr_pack_use(0);
    rtr_pack_use(4);
    CHECK(quest_story_flags_by_difficulty[0][0x7E] == 0xE0);

    CHECK(pack_of(3, 0x11, 3) == 1 && pack_of(3, 0x11, 4) == 2 && pack_of(3, 0x11, 5) == 3);
    CHECK(pack_of(3, 0x11, 2) == 0 && pack_of(3, 0x11, 6) == 0 && pack_of(3, 0x10, 3) == 0 && pack_of(0, 0x11, 3) == 0);
    CHECK(rtr_pack_item(nullptr) == 0);

    TObjPlayer* const player = reinterpret_cast<TObjPlayer*>(player_storage);
    TPlyItem* const inventory = reinterpret_cast<TPlyItem*>(inventory_storage);
    const TPlyItem* const other = reinterpret_cast<TPlyItem*>(other_storage);
    player->inventory_objects = inventory;
    TObjPlayer* const old_player = player_slot_table[0];
    const s32 old_client = local_client_id;
    const int old_views = split_screen_view_count;
    const s32 old_selection = TAdSinglePlyChrSelectGC::selection_index;
    TProtocol* const old_protocol = TLobby::protocol_instance;
    local_client_id = 0;
    player_slot_table[0] = player;
    split_screen_view_count = 1;
    TLobby::protocol_instance = nullptr;
    TAdSinglePlyChrSelectGC::selection_index = 0;
    tier_with({});
    CHECK(rtr_pack_capacity() == 30);
    CHECK(rtr_pack_usable(player, 1) && !rtr_pack_usable(player, 2) && !rtr_pack_usable(player, 3));
    tier_with({0x3F0});
    CHECK(rtr_pack_capacity() == 35 && rtr_pack_capacity_of(inventory) == 35);
    CHECK(rtr_pack_capacity_of(other) == 30 && rtr_pack_capacity_of(nullptr) == 30);
    CHECK(!rtr_pack_usable(player, 1) && rtr_pack_usable(player, 2) && !rtr_pack_usable(player, 3));
    CHECK(!rtr_pack_usable(nullptr, 2));
    tier_with({0x3F0, 0x3F1, 0x3F2});
    CHECK(rtr_pack_capacity() == 45);
    CHECK(!rtr_pack_usable(player, 3) && !rtr_pack_usable(player, 4));
    split_screen_view_count = 2;
    CHECK(rtr_pack_capacity() == 30);
    split_screen_view_count = 1;
    TLobby::protocol_instance = reinterpret_cast<TProtocol*>(other_storage); // online
    CHECK(rtr_pack_capacity() == 30);
    TLobby::protocol_instance = nullptr;
    TAdSinglePlyChrSelectGC::selection_index = 4; // a temporary character
    CHECK(rtr_pack_capacity() == 30);
    TAdSinglePlyChrSelectGC::selection_index = 0;
    player_slot_table[0] = nullptr;
    CHECK(rtr_pack_capacity() == 30);

    player_slot_table[0] = old_player;
    local_client_id = old_client;
    split_screen_view_count = old_views;
    TLobby::protocol_instance = old_protocol;
    TAdSinglePlyChrSelectGC::selection_index = old_selection;
    clear_all_story_flags();
    std::printf("preburst_rtr_packs: %d failures\n", failures);
    return failures != 0;
}
