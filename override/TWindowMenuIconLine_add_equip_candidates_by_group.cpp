// sonar-override: psov3 .text:0x80278BD8 change
// Return to Ragol's item packs (seam/rtr_packs.h): room for 45 items in place of 30.
#include "rtr_packs.h"

void TWindowMenuIconLine::add_equip_candidates_by_group(u16 item_type, u16 group) {
    s32 ids[rtr_most_items];
    TItem *item;
    u32 n;
    u32 i;
    TObjPlayer *player = get_player_by_client_id(client_index);
    if (player != NULL) {
        rtr_list_room = rtr_most_items;
        n = player->inventory_objects->run_and_get_result(ids);
        rtr_list_room = rtr_console_items;
        for (i = 0; i < n; i++) {
            item = find_item_by_id(ids[i]);
            if (item != NULL && item_type == item->get_item_type() && group == item->get_item_group() &&
                item->get_usable_action_flags(8, 0) != 0) {
                add_list_entry(item, ids[i]);
            }
        }
        if (entry_count <= 0) {
            add_list_entry(-1);
        }
        calc_content_extent();
    }
}
