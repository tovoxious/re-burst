// sonar-override: psov3 .text:0x802788A8 change
// Return to Ragol's item packs (seam/rtr_packs.h): room for 45 items in place of 30.
#include "rtr_packs.h"

void TWindowMenuIconLine::build_usable_item_list() {
    s32 list[rtr_most_items];
    TItem *item;
    u32 i;
    u32 count;
    TObjPlayer *player = get_player_by_client_id(client_index);
    if (player != NULL) {
        rtr_list_room = rtr_most_items;
        count = player->inventory_objects->run_and_get_result(list);
        rtr_list_room = rtr_console_items;
        for (i = 0; i < count; i++) {
            item = find_item_by_id(list[i]);
            if (item != NULL && item->get_usable_action_flags(4, 0) != 0) {
                add_list_entry(item, list[i]);
            }
        }
        if (entry_count <= 0) {
            add_list_entry(-1);
        }
        calc_content_extent();
    }
}
