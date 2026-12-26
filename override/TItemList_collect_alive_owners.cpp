// sonar-override: psov3 .text:0x801D53E8 change
// Return to Ragol's item packs (seam/rtr_packs.h): the callers' lists hold 30 items, so an item past the list's room is
// left out instead of written past its end.
#include "rtr_packs.h"

void TItemList::collect_alive_owners() {
    TItem *owner_if_alive;
    TItemList *down;

    down = (TItemList *)m_down;
    while (down != NULL) {
        if (inventory_walk_visit_count < rtr_list_room && is_item_valid(down)) {
            owner_if_alive = down->get_owner_if_alive();
            if (owner_if_alive != NULL) {
                *player_owner_collect_cursor = owner_if_alive;
                player_owner_collect_cursor += 1;
                inventory_walk_visit_count += 1;
            }
        }
        down->collect_alive_owners();
        down = (TItemList *)down->m_next;
    }
}
