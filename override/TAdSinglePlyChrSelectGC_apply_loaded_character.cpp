// sonar-override: psov3 .text:0x802002E8 change
// Return to Ragol's item packs (seam/rtr_packs_save.h): the records of items 31 to 45 are read from the same file.
#include "rtr_packs_save.h"

s32 TAdSinglePlyChrSelectGC::apply_loaded_character(int verify_only) {
    s32 r = TAdEnterSerialAccessGC::get_serial_seed();
    chr_select_serial_seeds[1] = r;
    chr_select_serial_seeds[0] = r;
    memcpy(card_character_save_buffer, character_save_file_buffer + sizeof(CardSaveHeader),
           sizeof(*card_character_save_buffer));
    rtr_records_load(RTR_CARD_MAIN, character_save_file_buffer, (size_t)character_save_file_block_count << 13);
    decrypt_char_data(card_character_save_buffer);
    if (check_slot_a_card_save() != CARD_SAVE_CHECK_OK) {
        return 0;
    }
    if (verify_only != 0) {
        return 1;
    }
    memcpy(selected_character_data, card_character_save_buffer->get_selected_slot(), sizeof(*selected_character_data));
    memcpy(active_character_save_record, card_character_save_buffer->get_selected_record(),
           sizeof(*active_character_save_record));
    load_quest_story_flags(0);
    if (get_game_mode() == 0) {
        if (check_flag(1) != 0) {
            reset_character_data();
        } else {
            TPlyCharData *chr = selected_character_data;
            if (chr->m_inventory.m_num_items == 0 && chr->m_stats.meseta == 0 &&
                active_character_save_record->bank_item_count == 0 && active_character_save_record->bank_meseta == 0) {
                init_class_starting_inventory(chr);
            }
        }
    }
    selected_character_data->m_inventory.m_language = current_language;
    set_state(0);
    return 1;
}
