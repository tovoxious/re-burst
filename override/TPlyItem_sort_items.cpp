// sonar-override: psov3 .text:0x801D4368 change
// Return to Ragol's item packs (seam/rtr_packs.h): the character's own capacity in place of 30.
#include "rtr_packs.h"

s32 TPlyItem::sort_items() {
    InventorySortBuffer *recs;
    s32 filled;
    InventorySortEntry *rec;
    s32 counted;
    TItemList *node_assigned;
    TItem *owner;
    InventorySortEntry *rec_checked;
    InventorySortEntry *rec_assigned;
    TItemList *node_checked;
    TItemList *node_filled;
    TItemList *node;
    s32 checked;

    if (item_list == NULL) {
        return 0;
    }
    if (!TItemList::is_item_valid(item_list)) {
        return 0;
    }
    if (item_count > rtr_pack_capacity_of(this) || item_count < 1) {
        return 0;
    }
    recs = new InventorySortBuffer(item_count);
    if (recs == NULL) {
        return 0;
    }
    if (recs->items == NULL) {
        delete recs;
        return 0;
    }
    counted = 0;
    node = (TItemList *)item_list->m_down;
    while (node != NULL) {
        if (TItemList::is_item_valid(node) && node->get_owner_if_alive() != NULL) {
            counted++;
        }
        node = (TItemList *)node->m_next;
    }
    if (counted != item_count) {
        delete recs;
        return 0;
    }
    filled = 0;
    rec = recs->items;
    node_filled = (TItemList *)item_list->m_down;
    while (node_filled != NULL) {
        if (TItemList::is_item_valid(node_filled) && (owner = node_filled->get_owner_if_alive()) != NULL) {
            rec->val = owner;
            rec->set_key(owner);
            rec++;
            filled++;
        }
        node_filled = (TItemList *)node_filled->m_next;
    }
    recs->sort_by_key();
    checked = 0;
    rec_checked = recs->items;
    node_checked = (TItemList *)item_list->m_down;
    while (node_checked != NULL) {
        if (TItemList::is_item_valid(node_checked) && node_checked->get_owner_if_alive() != NULL &&
            rec_checked->val != NULL) {
            rec_checked++;
            checked++;
        }
        node_checked = (TItemList *)node_checked->m_next;
    }
    if (filled != checked) {
        delete recs;
        return 0;
    }
    rec_assigned = recs->items;
    node_assigned = (TItemList *)item_list->m_down;
    while (node_assigned != NULL) {
        if (TItemList::is_item_valid(node_assigned) && node_assigned->get_owner_if_alive() != NULL) {
            if (rec_assigned->val != NULL) {
                node_assigned->set_owner(rec_assigned->val);
                rec_assigned++;
            }
        }
        node_assigned = (TItemList *)node_assigned->m_next;
    }
    delete recs;
    return 1;
}
