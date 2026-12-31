// sonar-override: psov3 .text:0x80221440 change
// Return to Ragol's item packs (seam/rtr_packs.h): room for 45 items in place of 30, here and in the window's rows
// (include/pso/ui/city/TShopJudgmentItemWindow.h).
#include "rtr_packs.h"

void TShopJudgmentItemWindow::build_item_list() {
    TItem *items[rtr_most_items];
    s32 n;
    s32 i;
    TItem *it;
    s32 j;
    s32 k;
    memset(entries, 0, sizeof(entries));
    rtr_list_room = rtr_most_items;
    n = player->inventory_objects->apply_shop_judgment(items);
    rtr_list_room = rtr_console_items;
    item_count = 0;
    for (i = 0; i < n; i++) {
        it = items[i];
        if (it != NULL && !it->is_identified()) {
            entries[item_count++].set(items[i], i);
        }
    }
    if (item_count != 0) {
        set_state(JUDGMENT_ITEM_WINDOW_SELECT_ITEM);
    } else {
        send_message(TEKKER_TEXT_NO_UNIDENTIFIED_ITEMS, 1);
        set_state(JUDGMENT_ITEM_WINDOW_CLOSED);
        return;
    }
    if (item_list == NULL) {
        item_list = create_item_list_window(get_appraisal_text(TEKKER_TEXT_TITLE), item_count, player->get_entity_id());
        for (j = 0; j < item_count; j++) {
            item_list->add_list_entry(entries[j].item, j);
        }
        item_list->calc_content_extent();
        return;
    }
    item_list->reset_list();
    for (k = 0; k < item_count; k++) {
        item_list->add_list_entry(entries[k].item, k);
    }
    item_list->calc_content_extent();
    item_list->clear_decided();
}
