// sonar-override: psov3 .text:0x801D5220 change
// Return to Ragol's item packs (seam/rtr_packs.h): a save's inventory holds 30 items, so an item past them is not
// written. Items 31 and up get their own place in the save with the full feature.
#include "rtr_packs.h"

void TItemList::count_owned_items() {
    TItemList *down;
    TItem *temp;

    down = (TItemList *)m_down;
    while (down != NULL) {
        if (inventory_walk_visit_count < rtr_console_items && is_item_valid(down) && ((temp = down->get_owner_if_alive()) != NULL) &&
            (temp->export_inventory_entry(owned_item_export_cursor) != 0)) {
            ++owned_item_export_cursor;
            inventory_walk_visit_count += 1;
        }
        down->count_owned_items();
        down = (TItemList *)down->m_next;
    }
}
