// sonar-override: psov3 .text:0x80200418 change
// Return to Ragol's item packs (seam/rtr_packs_save.h): the second card's own records of items 31 to 45, read from
// the same file and never mixed with the main card's.
#include "rtr_packs_save.h"

void decrypt_secondary_card_buffer(void) {
    s32 r = TAdEnterSerialAccessGC::get_serial_result();
    chr_select_serial_seeds[1] = r;
    chr_select_serial_seeds[0] = r;
    memcpy(secondary_card_character_save_buffer, character_save_file_buffer + sizeof(CardSaveHeader),
           sizeof(*secondary_card_character_save_buffer));
    rtr_records_load(RTR_CARD_SECOND, character_save_file_buffer, (size_t)character_save_file_block_count << 13);
    TAdSinglePlyChrSelectGC::decrypt_char_data(secondary_card_character_save_buffer);
    if (check_slot_b_card_save() == CARD_SAVE_CHECK_OK) {
        return;
    }
}
