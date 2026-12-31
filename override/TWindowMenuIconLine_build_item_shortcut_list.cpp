// sonar-override: psov3 .text:0x802789E0 change
// Return to Ragol's item packs (seam/rtr_packs.h): room for 45 items in place of 30.
#include "rtr_packs.h"

void TWindowMenuIconLine::build_item_shortcut_list() {
    u32 ids[rtr_most_items];
    TObjPlayer *player = get_player_by_client_id(client_index);
    u32 count;
    TItem *item;
    u32 i;
    if (player != NULL) {
        rtr_list_room = rtr_most_items;
        count = player->inventory_objects->run_and_get_result(reinterpret_cast<s32 *>(ids));
        rtr_list_room = rtr_console_items;
        for (i = 0; i < count; i++) {
            item = find_item_by_id(ids[i]);
            if (item != NULL && item->get_usable_action_flags(2, 0) != 0 && item->get_usable_action_flags(1, 0) == 0) {
                add_list_entry(item, ids[i]);
            }
        }
        if (entry_count <= 0) {
            add_list_entry(-1);
        }
        calc_content_extent();
    }
}
