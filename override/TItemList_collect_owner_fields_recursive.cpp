// sonar-override: psov3 .text:0x801D51A0 change
// Return to Ragol's item packs (seam/rtr_packs.h): the callers' lists hold 30 items, so an item past the list's room is
// left out instead of written past its end.
#include "rtr_packs.h"

void TItemList::collect_owner_fields_recursive() {
    TItemList *it;
    TItem *owner;
    for (it = (TItemList *)m_down; it != NULL; it = (TItemList *)it->m_next) {
        if (inventory_walk_visit_count < rtr_list_room && is_item_valid(it) && (owner = it->get_owner_if_alive()) != NULL) {
            *item_id_write_cursor++ = owner->get_item_id();
            inventory_walk_visit_count++;
        }
        it->collect_owner_fields_recursive();
    }
}
