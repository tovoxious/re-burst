// sonar-override: psov3 .text:0x801B81E8 change
// Return to Ragol's item packs (seam/rtr_packs_save.h): after the 30 items of the game's own list come the ones the
// character's record holds.
#include "rtr_packs_save.h"

void TObjPlayer::bind_saved_inventory_equipment(TObjPlayer *player, TPlyInventoryItem *records, int count) {
    if (records != NULL) {
        player->set_action_provider_variant((s16)default_action_provider_variant());
        for (s32 i = 0; i < count; i++) {
            equip_saved_item_if_slot_empty(player, records);
            ++records;
        }
        TPlyInventoryItem past[rtr_record_items];
        const int more = rtr_record_import(player, past);
        for (int i = 0; i < more; i++) {
            equip_saved_item_if_slot_empty(player, &past[i]);
        }
        if (!is_current_area_item_enabled()) {
            player->set_action_provider_variant((s16)default_action_provider_variant());
        }
    }
}
