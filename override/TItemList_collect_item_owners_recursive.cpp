// sonar-override: psov3 .text:0x801D535C change
// Return to Ragol's item packs (seam/rtr_packs.h): the callers' lists hold 30 items, so an item past the list's room is
// left out instead of written past its end.
#include "rtr_packs.h"

void TItemList::collect_item_owners_recursive() {
    TItemList *n;
    TItem *o;
    for (n = (TItemList *)m_down; n != NULL; n = (TItemList *)n->m_next) {
        if (inventory_walk_visit_count < rtr_list_room && is_item_valid(n)) {
            o = n->get_owner_if_alive();
            if ((o != NULL) && !o->is_at_tekker()) {
                *player_owner_collect_cursor = o;
                player_owner_collect_cursor += 1;
                inventory_walk_visit_count += 1;
            }
        }
        n->collect_item_owners_recursive();
    }
}
