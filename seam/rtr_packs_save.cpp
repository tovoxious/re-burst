// SPDX-License-Identifier: GPL-3.0-or-later
// Items 31 to 45 in the save (seam/rtr_packs_save.h).
#include "rtr_packs_save.h"

#include "rtr_packs.h"
#include "types.h"

#include "pso/item/TItemIdCounters.h"
#include "pso/network/TLobby.h"
#include "pso/network/client_id.h"
#include "pso/player/PlayerSlots.h"
#include "pso/player/TObjPlayer.h"
#include "pso/player/TPlyInventory.h"
#include "pso/player/TPlyItem.h"
#include "pso/system/CharacterSaveRecordLookup.h"
#include "pso/ui/frontend/TAdSinglePlyChrSelectGC.h"

#include <sonar/endian.h>

#include <cstdint>
#include <cstring>

namespace {

// A record: "RRPK", the character's creation time and the count of its items, then from 0x10 the items.
constexpr uint32_t record_magic = 0x5252504B;
constexpr size_t time_at = 4;
constexpr size_t count_at = 8;
constexpr size_t items_at = 0x10;
constexpr size_t item_size = 0x1C;
constexpr size_t table_size = rtr_record_slots * rtr_record_size;
constexpr size_t file_needed = rtr_records_offset + table_size;
static_assert(items_at + rtr_record_items * item_size <= rtr_record_size);
static_assert(rtr_console_items + rtr_record_items == rtr_most_items);
static_assert(sizeof(TPlyInventoryItem) == item_size);

uint8_t tables[2][table_size];
int session_slot = -1; // the record whose items this session's inventory received

bool exporting;
TPlyInventoryItem export_rows[rtr_record_items];

bool is_slot(s32 slot) { return slot >= 0 && slot < rtr_record_slots; }

uint8_t* record_of(int slot) { return tables[RTR_CARD_MAIN] + size_t(slot) * rtr_record_size; }

void clear_record(uint8_t* record) {
    sl_store_be32(record, 0);
    record[count_at] = 0;
}

uint32_t creation_time() {
    return active_character_save_record == nullptr ? 0 : active_character_save_record->creation_seconds;
}

void item_from_console(TPlyInventoryItem* item, const uint8_t* bytes) {
    std::memcpy(item->m_present, bytes, 4);
    item->m_flags = sl_load_be32(bytes + 4);
    std::memcpy(item->m_data.data1.data_u8, bytes + 8, 12);
    item->m_data.id = sl_load_be32(bytes + 20);
    item->m_data.data2.data_u32 = sl_load_be32(bytes + 24);
}

void item_to_console(uint8_t* bytes, const TPlyInventoryItem* item) {
    std::memcpy(bytes, item->m_present, 4);
    sl_store_be32(bytes + 4, item->m_flags);
    std::memcpy(bytes + 8, item->m_data.data1.data_u8, 12);
    sl_store_be32(bytes + 20, item->m_data.id);
    sl_store_be32(bytes + 24, item->m_data.data2.data_u32);
}

} // namespace

void rtr_records_load(rtr_card card, const unsigned char* file, size_t size) {
    if (file != nullptr && size >= file_needed)
        std::memcpy(tables[card], file + rtr_records_offset, table_size);
    else
        std::memset(tables[card], 0, table_size);
}

void rtr_records_store(rtr_card card, unsigned char* file, size_t size) {
    if (file != nullptr && size >= file_needed)
        std::memcpy(file + rtr_records_offset, tables[card], table_size);
}

void rtr_record_copy(const unsigned char* from, size_t from_size, int from_slot, unsigned char* to, size_t to_size,
                     int to_slot) {
    if (to == nullptr || to_size < file_needed || !is_slot(to_slot))
        return;
    unsigned char* const target = to + rtr_records_offset + size_t(to_slot) * rtr_record_size;
    if (from != nullptr && from_size >= file_needed && is_slot(from_slot))
        std::memmove(target, from + rtr_records_offset + size_t(from_slot) * rtr_record_size, rtr_record_size);
    else
        std::memset(target, 0, rtr_record_size);
}

void rtr_record_forget(void) {
    if (is_slot(TAdSinglePlyChrSelectGC::selection_index))
        clear_record(record_of(TAdSinglePlyChrSelectGC::selection_index));
}

int rtr_record_import(TObjPlayer* player, TPlyInventoryItem* rows) {
    if (player == nullptr || player->get_entity_id() != local_client_id)
        return 0;
    session_slot = rtr_packs_count() ? int(TAdSinglePlyChrSelectGC::selection_index) : -1;
    if (session_slot < 0)
        return 0;
    uint8_t* const record = record_of(session_slot);
    if (sl_load_be32(record) != record_magic)
        return 0;
    const int count = record[count_at];
    if (creation_time() == 0 || sl_load_be32(record + time_at) != creation_time() || count > rtr_record_items) {
        clear_record(record);
        return 0;
    }
    for (int i = 0; i < count; ++i) {
        item_from_console(&rows[i], record + items_at + size_t(i) * item_size);
        rows[i].m_data.id = advance_item_id_counter(static_cast<u16>(player->get_entity_id()));
    }
    return count;
}

void rtr_record_export_begin(const TPlyItem* inventory) {
    const TObjPlayer* const player =
        local_client_id >= 0 && local_client_id < CLIENT_SLOT_COUNT ? player_slot_table[local_client_id] : nullptr;
    exporting = session_slot >= 0 && inventory != nullptr && player != nullptr &&
                player->inventory_objects == inventory && rtr_packs_count() &&
                TAdSinglePlyChrSelectGC::selection_index == session_slot;
}

TPlyInventoryItem* rtr_record_export_row(int index) {
    const int row = index - rtr_console_items;
    return exporting && row >= 0 && row < rtr_record_items ? &export_rows[row] : nullptr;
}

int rtr_record_export_end(int items) {
    if (exporting) {
        exporting = false;
        const int count = items > rtr_console_items ? items - rtr_console_items : 0;
        uint8_t* const record = record_of(session_slot);
        std::memset(record, 0, rtr_record_size);
        sl_store_be32(record, record_magic);
        sl_store_be32(record + time_at, creation_time());
        record[count_at] = static_cast<uint8_t>(count);
        for (int i = 0; i < count; ++i)
            item_to_console(record + items_at + size_t(i) * item_size, &export_rows[i]);
    }
    return items > rtr_console_items ? rtr_console_items : items;
}
