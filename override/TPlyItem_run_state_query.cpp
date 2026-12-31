// sonar-override: psov3 .text:0x801D48C4 change
// Return to Ragol's item packs (seam/rtr_packs_save.h): items 31 to 45 go to the character's own record, and the
// game is told of at most 30.
#include "rtr_packs_save.h"

int TPlyItem::run_state_query(TPlyInventoryItem *out) {
    owned_item_export_cursor = out;
    inventory_walk_visit_count = 0;
    rtr_record_export_begin(this);
    item_list->count_owned_items();
    return rtr_record_export_end(inventory_walk_visit_count);
}
