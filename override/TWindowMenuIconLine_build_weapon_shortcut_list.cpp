// sonar-override: psov3 .text:0x80278AB4 change
// Return to Ragol's item packs (seam/rtr_packs.h): room for 45 items in place of 30.
#include "rtr_packs.h"

void TWindowMenuIconLine::build_weapon_shortcut_list() {
    s32 ids[rtr_most_items];
    s16 reason;
    s32 weapon_id;
    u32 count;
    TItem *weapon;
    TObjPlayer *player;
    TItem *item;
    u32 i;

    player = get_player_by_client_id(client_index);
    if (player != NULL) {
        rtr_list_room = rtr_most_items;
        count = player->inventory_objects->run_and_get_result(ids);
        rtr_list_room = rtr_console_items;
        for (i = 0; i < count; i++) {
            item = find_item_by_id(ids[i]);
            if (item != NULL && item->get_item_type() == ITEM_TYPE_WEAPON &&
                item->check_equip_requirements(player, &reason) != 0 && !item->test_item_flags(ITEM_FLAG_EQUIPPED) &&
                item->get_usable_action_flags(8, 0) != 0) {
                add_list_entry(item, ids[i]);
            }
        }
        // The equipped weapon is listed after the inventory.
        weapon = TObjPlayer::get_slot_value(player->equipped_items.items, EQUIP_SLOT_WEAPON);
        if (weapon != NULL) {
            weapon_id = weapon->get_item_id();
            add_list_entry(weapon, weapon_id);
        }
        if (entry_count <= 0) {
            add_list_entry(-1);
        }
        calc_content_extent();
    }
}
