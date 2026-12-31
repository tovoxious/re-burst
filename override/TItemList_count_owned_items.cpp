// sonar-override: psov3 .text:0x801D5220 change
// Return to Ragol's item packs (seam/rtr_packs.h): a save's inventory holds 30 items. The ones past them go to
// their own rows, which the save keeps behind the game's data (seam/rtr_packs_save.h).
#include "rtr_packs.h"
#include "rtr_packs_save.h"

void TItemList::count_owned_items() {
    TItemList *down;
    TItem *temp;

    down = (TItemList *)m_down;
    while (down != NULL) {
        if (is_item_valid(down) && ((temp = down->get_owner_if_alive()) != NULL)) {
            const bool past = inventory_walk_visit_count >= rtr_console_items;
            TPlyInventoryItem *row = past ? rtr_record_export_row(inventory_walk_visit_count) : owned_item_export_cursor;
            if (row != NULL && temp->export_inventory_entry(row) != 0) {
                if (!past) {
                    ++owned_item_export_cursor;
                }
                inventory_walk_visit_count += 1;
            }
        }
        down->count_owned_items();
        down = (TItemList *)down->m_next;
    }
}
