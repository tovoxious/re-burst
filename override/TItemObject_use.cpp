// sonar-override: psov3 .text:0x8011626C change
// Return to Ragol's item packs (seam/rtr_packs.h): a pack raises the capacity, with the sound and the effect of any
// used item, and is used up. One that may not be used stays.
#include "rtr_packs.h"

void TItemObject::use() {
    if (is_wrapped()) {
        unwrap();
        return;
    }
    const int pack = rtr_pack_item(this);
    if (pack != 0) {
        if (rtr_pack_usable(owner, pack)) {
            rtr_pack_use(pack);
            apply_switch_attack(431);
            notify_owner(0x5B211);
            consume_item_by_id(get_item_id());
        }
        return;
    }
    if (owner != NULL) {
        skip_use_feedback = 0;
        apply_use_effect();
        if (skip_use_feedback == 0) {
            apply_switch_attack(431);
            notify_owner(0x5B211);
        }
        if (get_item_flags() & ITEM_FLAG_CONSUMABLE) {
            consume_item_by_id(get_item_id());
        }
    }
}
