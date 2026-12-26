// sonar-override: psov3 .text:0x8027ABFC change
// Return to Ragol's item packs (seam/rtr_packs.h): room for 45 items in place of 30.
#include "rtr_packs.h"

void TWindowSubItemList::build_item_list() {
    s32 ids[rtr_most_items];
    TObjPlayer *pl;
    player_stats *stats;
    u32 i;
    TItem *it;

    pl = get_player_by_client_id(client_index);
    if (pl != NULL) {
        rtr_list_room = rtr_most_items;
        item_count = pl->inventory_objects->run_and_get_result(ids);
        rtr_list_room = rtr_console_items;
        for (i = 0; i < item_count; i++) {
            it = find_item_by_id(ids[i]);
            if (it != NULL) {
                add_list_entry(it, ids[i]);
            }
        }
        for (i = 0; i < 5; i++) {
            add_battle_stat_entry(i, get_battle_item_id(i), 0);
        }
        stats = pl->get_stats();
        if (stats != NULL && stats->meseta > 0) {
            add_meseta_entry(stats->meseta, -0xFF);
        }
        if (entry_count <= 0) {
            add_list_entry(-1);
        }
        calc_content_extent();
    }
}
