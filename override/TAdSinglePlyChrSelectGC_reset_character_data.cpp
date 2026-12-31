// sonar-override: psov3 .text:0x80200B28 change
// Return to Ragol's item packs (seam/rtr_packs_save.h): items 31 to 45 are wiped with the first 30.
#include "rtr_packs_save.h"

void TAdSinglePlyChrSelectGC::reset_character_data(void) {
    s32 i;
    TPlyInventoryItem *result;

    rtr_record_forget();
    if (selected_character_data != NULL) {
        result = card_character_save_buffer->get_selected_slot()->chardata.m_inventory.get_items();
        i = 0;
        do {
            result->clear();
            i += 1;
            result++;
        } while (i < 30);
        selected_character_data->m_inventory.m_num_items = 0;
        init_class_starting_inventory(selected_character_data);
        TPlyCharData *character = selected_character_data;
        init_character_stats_for_level(character->m_disp_part2.char_class, character, character->m_stats.level);
        selected_character_data->reset_technique_levels();
        selected_character_data->m_stats.meseta = 0;
    }
    if (active_character_save_record != NULL) {
        memset(active_character_save_record->bank_items, 0, sizeof(active_character_save_record->bank_items));
        active_character_save_record->bank_item_count = 0;
        active_character_save_record->bank_meseta = 0;
        memset(&active_character_save_record->challenge, 0, sizeof(active_character_save_record->challenge));
    }
}
