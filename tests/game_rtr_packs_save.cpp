// SPDX-License-Identifier: GPL-3.0-or-later
// Items 31 to 45 in the card file (seam/rtr_packs_save.cpp, preburst_rtr_packs_save): the console release's bytes, and
// its rules for whose items they are, on stand-ins for the local player, its inventory and its save record. The items
// in the running game: --rtr-packs-check (seam/rtr_packs_check.cpp).
#include "rtr_packs.h"
#include "rtr_packs_save.h"
#include "types.h"

#include "pso/item/TItemIdCounters.h"
#include "pso/network/TLobby.h"
#include "pso/network/client_id.h"
#include "pso/player/PlayerSlots.h"
#include "pso/player/TObjPlayer.h"
#include "pso/player/TPlyInventory.h"
#include "pso/player/TPlyItem.h"
#include "pso/system/CharacterSaveRecordLookup.h"
#include "pso/system/scene/OfflineGameScene.h"
#include "pso/ui/frontend/TAdSinglePlyChrSelectGC.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_rtr_packs_save.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

using File = std::vector<unsigned char>;
constexpr size_t file_size = 0x16000; // PSO_CHARACTER's 11 blocks

// Never constructed: the rules only read these members.
alignas(16) unsigned char player_storage[sizeof(TObjPlayer)];
alignas(16) unsigned char inventory_storage[sizeof(TPlyItem)];
alignas(16) unsigned char other_storage[sizeof(TPlyItem)];
alignas(16) unsigned char record_storage[sizeof(CharacterSaveRecord)];

TObjPlayer* const player = reinterpret_cast<TObjPlayer*>(player_storage);
TPlyItem* const inventory = reinterpret_cast<TPlyItem*>(inventory_storage);
CharacterSaveRecord* const save_record = reinterpret_cast<CharacterSaveRecord*>(record_storage);

// A record as the console writes it: item n is a Saber with n in its fourth byte, its id 0x00010000 + n.
void put(File& file, int slot, unsigned created, int count) {
    unsigned char* const record = &file[rtr_records_offset + size_t(slot) * rtr_record_size];
    const unsigned char head[9] = {'R',
                                   'R',
                                   'P',
                                   'K',
                                   static_cast<unsigned char>(created >> 24),
                                   static_cast<unsigned char>(created >> 16),
                                   static_cast<unsigned char>(created >> 8),
                                   static_cast<unsigned char>(created),
                                   static_cast<unsigned char>(count)};
    std::memcpy(record, head, sizeof head);
    for (int n = 0; n < count && n < rtr_record_items; ++n) {
        const unsigned char id = static_cast<unsigned char>(n);
        const unsigned char item[0x1C] = {1, 0, 0, 0, 0, 0, 0, 8, 0, 1,  0, id, 0, 0,
                                          0, 0, 0, 0, 0, 0, 0, 1, 0, id, 1, 2,  3, 4};
        std::memcpy(record + 0x10 + n * 0x1C, item, sizeof item);
    }
}

int import(TPlyInventoryItem* rows) {
    std::memset(static_cast<void*>(rows), 0, sizeof(TPlyInventoryItem) * rtr_record_items);
    return rtr_record_import(player, rows);
}

// An export of `items` items, the ones past the 30th taken from rows, and the file a save then writes.
int save(File& file, const TPlyItem* owner, int items, const TPlyInventoryItem* rows) {
    rtr_record_export_begin(owner);
    for (int i = rtr_console_items; i < items; ++i)
        if (TPlyInventoryItem* const row = rtr_record_export_row(i))
            *row = rows[i - rtr_console_items];
    const int told = rtr_record_export_end(items);
    rtr_records_store(RTR_CARD_MAIN, file.data(), file.size());
    return told;
}

bool slot_is(const File& file, int slot, const File& other, int other_slot) {
    return std::memcmp(&file[rtr_records_offset + size_t(slot) * rtr_record_size],
                       &other[rtr_records_offset + size_t(other_slot) * rtr_record_size], rtr_record_size) == 0;
}

} // namespace

int preburst_check_rtr_packs_save() {
    TObjPlayer* const old_player = player_slot_table[0];
    const s32 old_client = local_client_id;
    const int old_views = split_screen_view_count;
    const s32 old_selection = TAdSinglePlyChrSelectGC::selection_index;
    TProtocol* const old_protocol = TLobby::protocol_instance;
    CharacterSaveRecord* const old_record = active_character_save_record;
    auto* const old_lobby_ids = item_id_counter_table;
    auto* const old_ids = item_sync_counter_table;
    static s32 ids[12];
    item_id_counter_table = reinterpret_cast<decltype(item_id_counter_table)>(ids);
    item_sync_counter_table = reinterpret_cast<decltype(item_sync_counter_table)>(ids);
    player->inventory_objects = inventory;
    player_slot_table[0] = player;
    local_client_id = 0;
    split_screen_view_count = 1;
    TLobby::protocol_instance = nullptr;
    TAdSinglePlyChrSelectGC::selection_index = 2;
    active_character_save_record = save_record;
    save_record->creation_seconds = 0x12345678;

    TPlyInventoryItem rows[rtr_record_items];
    File card(file_size, 0);
    put(card, 0, 0x11111111, 3);
    put(card, 2, 0x12345678, 15);

    // The console's items, in the game's own order of bytes, each with an id of this session.
    rtr_records_load(RTR_CARD_MAIN, card.data(), card.size());
    CHECK(import(rows) == 15);
    CHECK(rows[0].m_present[0] == 1 && rows[0].m_flags == 8 && rows[14].m_data.data1.data_u8[3] == 14);
    CHECK(rows[0].m_data.data1.data_u8[1] == 1 && rows[0].m_data.data2.data_u32 == 0x01020304);
    CHECK(rows[0].m_data.id != rows[1].m_data.id);

    // Written back they are the bytes they were, but for the ids, and the other characters' records are untouched.
    for (int n = 0; n < 15; ++n)
        rows[n].m_data.id = 0x00010000 + n;
    File saved(file_size, 0);
    CHECK(save(saved, inventory, 45, rows) == 30);
    CHECK(saved == card);

    // Fewer items: the rest of the record is cleared. 30 or fewer leave a record of none.
    CHECK(save(saved, inventory, 33, rows) == 30);
    rtr_records_load(RTR_CARD_MAIN, saved.data(), saved.size());
    CHECK(import(rows) == 3 && slot_is(saved, 0, card, 0));
    CHECK(save(saved, inventory, 12, rows) == 12);
    rtr_records_load(RTR_CARD_MAIN, saved.data(), saved.size());
    CHECK(import(rows) == 0);

    // Another inventory's export changes nothing and is told of 30 at most.
    rtr_records_load(RTR_CARD_MAIN, card.data(), card.size());
    CHECK(import(rows) == 15);
    CHECK(save(saved, reinterpret_cast<TPlyItem*>(other_storage), 40, rows) == 30 && saved == card);

    // Split screen, online and a temporary character play with 30, and their saves keep the 15 as they are.
    split_screen_view_count = 2;
    CHECK(import(rows) == 0);
    split_screen_view_count = 1;
    CHECK(save(saved, inventory, 30, rows) == 30 && saved == card);
    TLobby::protocol_instance = reinterpret_cast<TProtocol*>(other_storage);
    CHECK(import(rows) == 0);
    TLobby::protocol_instance = nullptr;
    CHECK(save(saved, inventory, 5, rows) == 5 && saved == card);
    TAdSinglePlyChrSelectGC::selection_index = 4;
    CHECK(import(rows) == 0 && save(saved, inventory, 30, rows) == 30 && saved == card);
    // Loaded as one character, another selected by the save: neither's record is written.
    TAdSinglePlyChrSelectGC::selection_index = 2;
    CHECK(import(rows) == 15);
    TAdSinglePlyChrSelectGC::selection_index = 0;
    CHECK(save(saved, inventory, 30, rows) == 30 && saved == card);
    TAdSinglePlyChrSelectGC::selection_index = 2;

    // Another character's record in this slot, and a damaged count, give nothing.
    put(card, 2, 0x12345679, 15);
    rtr_records_load(RTR_CARD_MAIN, card.data(), card.size());
    CHECK(import(rows) == 0);
    put(card, 2, 0x12345678, 16);
    rtr_records_load(RTR_CARD_MAIN, card.data(), card.size());
    CHECK(import(rows) == 0);

    // The wipe before a game takes the selected character's only.
    put(card, 2, 0x12345678, 15);
    rtr_records_load(RTR_CARD_MAIN, card.data(), card.size());
    rtr_record_forget();
    rtr_records_store(RTR_CARD_MAIN, saved.data(), saved.size());
    CHECK(import(rows) == 0 && slot_is(saved, 0, card, 0) && !slot_is(saved, 2, card, 2));

    // The second card's records are its own. A file too short has none, and is not written past its end.
    File second(file_size, 0);
    put(second, 1, 0x22222222, 4);
    rtr_records_load(RTR_CARD_MAIN, card.data(), card.size());
    rtr_records_load(RTR_CARD_SECOND, second.data(), second.size());
    rtr_records_store(RTR_CARD_MAIN, saved.data(), saved.size());
    CHECK(saved == card);
    rtr_records_store(RTR_CARD_SECOND, saved.data(), saved.size());
    CHECK(saved == second);
    File small(0x12000, 0x5A);
    const File small_before = small;
    rtr_records_store(RTR_CARD_MAIN, small.data(), small.size());
    CHECK(small == small_before);
    rtr_records_load(RTR_CARD_MAIN, small.data(), small.size());
    CHECK(import(rows) == 0);

    // A character copied to another file takes its record along, or empties the slot's when it has none.
    rtr_record_copy(card.data(), card.size(), 2, second.data(), second.size(), 1);
    CHECK(slot_is(second, 1, card, 2));
    rtr_record_copy(small.data(), small.size(), 0, second.data(), second.size(), 1);
    CHECK(second == File(file_size, 0));

    rtr_records_load(RTR_CARD_MAIN, nullptr, 0);
    rtr_records_load(RTR_CARD_SECOND, nullptr, 0);
    player_slot_table[0] = old_player;
    local_client_id = old_client;
    split_screen_view_count = old_views;
    TAdSinglePlyChrSelectGC::selection_index = old_selection;
    TLobby::protocol_instance = old_protocol;
    active_character_save_record = old_record;
    item_id_counter_table = old_lobby_ids;
    item_sync_counter_table = old_ids;
    std::printf("preburst_rtr_packs_save: %d failures\n", failures);
    return failures != 0;
}
