// sonar-override: psov3 .text:0x801B90C0 change
// Return to Ragol's item packs (seam/rtr_packs.h): the character's own capacity in place of 30.
#include "rtr_packs.h"

s32 TObjPlayer::can_pickup_item(TItemData *item_data) {
    s32 room;
    s32 max_stack_size;
    TItem *held;

    if (item_data->lookup_item_def() != 0) {
        if ((u8) * (u8 *)item_data == 4) {
            return get_actor_meseta() < MESETA_MAX;
        }
        TItemList *list = this->inventory_objects->set_mode_and_refresh_object(item_data);
        if (list != NULL) {
            held = list->get_owner_if_alive();
            if (held == NULL) {
                return 0;
            }
            max_stack_size = held->get_max_stack_size();
            room = max_stack_size - held->get_amount();
            return (item_data->get_stack_count() <= room) ? 1 : 0;
        }
    }
    if (this->inventory_objects->item_count >= rtr_pack_capacity_of(this->inventory_objects)) {
        return 0;
    }
    return 1;
}
