// sonar-override: psov3 .text:0x801B91F0 change
// Return to Ragol's item packs (seam/rtr_packs.h): the character's own capacity in place of 30.
#include "rtr_packs.h"

s32 TObjPlayer::can_inventory_accept_item(TItemData *item) {
    s32 max;
    s32 n;
    TItem *owner;
    if (item->lookup_item_def() != 0) {
        if (item->data1.data_u8[0] == ITEM_TYPE_MESETA) {
            return 1;
        }
        TItemList *list = this->inventory_objects->set_mode_and_refresh_object(item);
        if (list == NULL) {
            if (this->inventory_objects->item_count >= rtr_pack_capacity_of(this->inventory_objects)) {
                return 0;
            }
            return item->get_max_stack_size();
        }
        owner = list->get_owner_if_alive();
        if (owner == NULL) {
            return 0;
        }
        n = owner->get_max_stack_size();
        n -= owner->get_amount();
        max = item->get_stack_count();
        return (n < max) ? 0 : n;
    }
    return this->inventory_objects->item_count < rtr_pack_capacity_of(this->inventory_objects);
}
