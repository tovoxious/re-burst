// sonar-override: psov3 .text:0x8021CF04 change
// Return to Ragol's item packs (seam/rtr_packs.h): room for 45 items in place of 30, here and in the window's rows
// (include/pso/ui/city/TShopEquipmentSellWindow.h).
#include "rtr_packs.h"

void TShopEquipmentSellWindow::build_sell_list() {
    TItem *items[rtr_most_items];
    rtr_list_room = rtr_most_items;
    s32 n = this->player->inventory_objects->count_matching_items(items);
    rtr_list_room = rtr_console_items;
    s32 i;
    s32 v;
    TItemList *list;
    this->entry_count = 0;
    for (i = 0; i < n; i++) {
        if (items[i] != NULL) {
            v = get_item_data_value(items[i]);
            if (v > 0 && items[i]->copy_to_item_data(&this->entries[this->entry_count].data) != 0) {
                this->entries[this->entry_count].item = items[i];
                this->entries[this->entry_count].data.data2.price = v / 8;
                this->entries[this->entry_count].index = i;
                this->entry_count++;
            }
        }
    }
    if (this->entry_count == 0) {
        set_state(SHOP_SELL_CLOSE_EMPTY);
        if (this->item_list != NULL) {
            this->item_list->reset_list();
        }
        return;
    }
    display_shop_message(SHOP_TEXT_WHAT_TO_SELL, 1);
    set_state(SHOP_SELL_SELECT);
    if (this->item_list == NULL) {
        this->item_list =
            create_item_list_window(get_shop_text(this->title_text), this->entry_count, this->player->get_entity_id());
        for (i = 0; i < this->entry_count; i++) {
            this->item_list->add_item(this->entries[i].item, this->entries[i].data.data2.price, i);
        }
        this->item_list->calc_content_extent();
    } else {
        this->item_list->reset_list();
        for (i = 0; i < this->entry_count; i++) {
            this->item_list->add_item(this->entries[i].item, this->entries[i].data.data2.price, i);
        }
        if (this->cursor > this->entry_count - 1) {
            this->cursor = this->entry_count - 1;
        }
        this->item_list->calc_content_extent();
        this->item_list->set_cursor_index(this->cursor);
        this->item_list->clear_decided();
    }
    if (this->help_window == NULL) {
        this->help_window = new TWindowHelpItem(get_window_layout_position(39), this->player->get_entity_id());
        if (this->help_window != NULL && get_active_view_count() > 2) {
            this->help_window->set_scale(0.75f, 0.75f);
        }
        this->help_window->set_displayed_item_by_id(this->entries[0].data.id);
    } else if (this->item_list != NULL) {
        v = this->item_list->get_cursor_value();
        this->help_window->set_displayed_item_by_id(this->entries[v].data.id);
    }
    if (this->owned_window == NULL) {
        this->owned_window = create_window_quantity(get_player_entity_id());
        list = this->player->inventory_objects->set_mode_and_refresh_object(&this->entries[0].data);
        if (list != NULL) {
            this->owned_window->set_entry_count(list->get_owner_if_alive());
        } else {
            this->owned_window->set_entry_count(NULL);
        }
    } else if (this->item_list != NULL) {
        v = this->item_list->get_cursor_value();
        list = this->player->inventory_objects->set_mode_and_refresh_object(&this->entries[v].data);
        if (list != NULL) {
            this->owned_window->set_entry_count(list->get_owner_if_alive());
        } else {
            this->owned_window->set_entry_count(NULL);
        }
    }
    if (this->cost_window == NULL) {
        this->cost_window = create_cost_window(this->player->get_entity_id());
        if (this->cost_window != NULL && this->entries[0].data.data2.price > 0) {
            this->cost_window->set_cost(this->entries[0].data.data2.price);
        }
    } else if (this->entries[this->cursor].data.data2.price > 0) {
        this->cost_window->set_cost(this->entries[this->cursor].data.data2.price);
    }
}
