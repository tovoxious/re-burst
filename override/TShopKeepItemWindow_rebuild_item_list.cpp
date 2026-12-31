// sonar-override: psov3 .text:0x80221F08 change
// Return to Ragol's item packs (seam/rtr_packs.h): room for 45 items in place of 30, here and in the window's rows
// (include/pso/ui/city/TShopKeepItemWindow.h).
#include "rtr_packs.h"

void TShopKeepItemWindow::rebuild_item_list() {
    TItem *buf[rtr_most_items];
    s32 count;
    s32 i;
    s32 cur;
    this->deposit_count = 1;
    rtr_list_room = rtr_most_items;
    count = player->inventory_objects->count_matching_items(buf);
    rtr_list_room = rtr_console_items;
    this->entry_count = 0;
    for (i = 0; i < count; i++) {
        if (buf[i] != NULL && buf[i]->copy_to_item_data(&this->entries[this->entry_count].data) != 0) {
            this->entries[this->entry_count].item = buf[i];
            this->entries[this->entry_count].inventory_index = i;
            this->entry_count++;
        }
    }
    if (this->entry_count != 0) {
        set_state(SHOP_KEEP_ITEM_SELECT);
    } else {
        display_shop_message(SHOP_TEXT_CHECK_ROOM_NO_ITEMS, 1);
        set_state(SHOP_KEEP_ITEM_CLOSE_CANCEL);
        return;
    }
    if (this->item_list_window == NULL) {
        this->item_list_window =
            create_item_list_window(get_shop_text(SHOP_TEXT_CHECK_ROOM), 64, this->player->get_entity_id());
        for (s32 j = 0; j < this->entry_count; j++) {
            this->item_list_window->add_list_entry(this->entries[j].item, j);
        }
        this->item_list_window->calc_content_extent();
        cur = this->item_list_window->get_cursor_index();
    } else {
        this->item_list_window->save_cursor_selection();
        this->item_list_window->reset_list();
        for (s32 j = 0; j < this->entry_count; j++) {
            this->item_list_window->add_list_entry(this->entries[j].item, j);
        }
        this->item_list_window->clamp_selection_to_valid_entry();
        this->item_list_window->calc_content_extent();
        this->item_list_window->clear_decided();
        cur = this->item_list_window->get_cursor_index();
    }
    if (this->help_window == NULL) {
        this->help_window = new TWindowHelpItem(get_window_layout_position(39), this->player->get_entity_id());
        if (this->help_window != NULL && get_active_view_count() > 2) {
            this->help_window->set_scale(0.75f, 0.75f);
        }
        this->help_window->set_displayed_item_by_id(this->entries[cur].item->get_item_id());
        this->help_item_index = cur;
    } else {
        this->help_window->set_displayed_item_by_id(this->entries[cur].item->get_item_id());
        this->help_item_index = cur;
    }
}
