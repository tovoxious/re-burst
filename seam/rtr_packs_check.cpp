// SPDX-License-Identifier: GPL-3.0-or-later
// The item packs in the running game (adapter/preburst_port.c, --rtr-packs-check): once Pioneer 2 stands, a new
// character is given items the way the game gives them, uses the packs in and out of order, and fills each capacity.
// Each check is a line "preburst_rtr_check: ok|FAILED <what>", then "preburst_rtr_check: <n> failures". It changes the
// character, so it is only for a run without a save. Nothing runs when it was not asked for.
//
// --rtr-packs-gift is for a playtest instead: a character who has used no pack and holds none gets two Rico's Blessings
// and an Elly's Grace, and then Sabers until the pack is full. It is asked for only with a test character.
#include "preburst_seam.h"
#include "rtr_packs.h"

#include "pso/ui/CounterTextLookup.h"
#include "pso/ui/city/TShopEquipmentSellWindow.h"
#include "pso/ui/city/TShopKeepItemWindow.h"
#include "pso/ui/window/TWindowDeposit.h"
#include "pso/ui/window/TWindowItemNumber.h"
#include "pso/item/TItem.h"
#include "pso/item/TItemData.h"
#include "pso/item/TItemIdCounters.h"
#include "pso/map/FloorArea.h"
#include "pso/map/FloorTransition.h"
#include "pso/network/client_id.h"
#include "pso/player/PlayerCommands.h"
#include "pso/player/PlayerSlots.h"
#include "pso/player/TObjPlayer.h"
#include "pso/player/TPlyInventory.h"
#include "pso/player/TPlyItem.h"
#include "pso/system/MainPhaseState.h"
#include "pso/system/task/TMainTask.h"
#include "pso/ui/keyboard/SystemBootInit.h"
#include "pso/ui/window/TWindowSubEquipKind.h"
#include "pso/ui/window/TWindowSubItemList.h"
#include "pso/ui/window/WindowLayout.h"
#include "pso/ui/window/WindowLayoutEntries.h"

#include <cstdio>
#include <cstring>

namespace {

constexpr s32 offline_game_phase = 14;
constexpr int first_step = 300; // updates after Pioneer 2 stands
constexpr int step_length = 30; // for a used item to go

bool asked;
bool gift_asked;
int stood;
int failures;

void check(bool ok, const char* what) {
    failures += !ok;
    std::printf("preburst_rtr_check: %s %s\n", ok ? "ok" : "FAILED", what);
}

int held(TObjPlayer* player) { return player->inventory_objects->item_count; }

void give(TObjPlayer* player, u8 type, u8 group, u8 index) {
    TItemData data;
    std::memset(&data, 0, sizeof data);
    data.data1.data_u8[0] = type;
    data.data1.data_u8[1] = group;
    data.data1.data_u8[2] = index;
    data.id = advance_item_id_counter(static_cast<u16>(player->get_entity_id()));
    give_item_to_client(static_cast<u16>(local_client_id), &data);
}

// Sabers until the pack is full, then one more, which must not fit.
void fill(TObjPlayer* player, int capacity, const char* what) {
    for (int i = 0; i < rtr_most_items + 1 && held(player) < capacity; ++i)
        give(player, 0, 1, 0);
    const bool full = held(player) == capacity;
    give(player, 0, 1, 0);
    check(full && held(player) == capacity, what);
}

s32 find_pack(TObjPlayer* player, int pack) {
    s32 ids[rtr_most_items];
    rtr_list_room = rtr_most_items;
    const int count = player->inventory_objects->run_and_get_result(ids);
    rtr_list_room = rtr_console_items;
    for (int i = 0; i < count; ++i)
        if (rtr_pack_item(find_item_by_id(ids[i])) == pack)
            return ids[i];
    return -1;
}

bool use(TObjPlayer* player, int pack) {
    const s32 id = find_pack(player, pack);
    return id != -1 && try_send_6x27_use_item(player, id) != 0;
}

// The character file's copy and a list of the game's size: 30 written, and nothing past them.
void check_lists(TObjPlayer* player) {
    TPlyInventoryItem saved[rtr_console_items + 2];
    TPlyInventoryItem saved_before[2];
    s32 ids[rtr_console_items + 2];
    s32 ids_before[2];
    std::memset(saved, 0x5A, sizeof saved);
    std::memset(saved_before, 0x5A, sizeof saved_before);
    std::memset(ids, 0x5A, sizeof ids);
    std::memset(ids_before, 0x5A, sizeof ids_before);
    const int exported = player->inventory_objects->run_state_query(saved);
    const int listed = player->inventory_objects->run_and_get_result(ids);
    const bool untouched = std::memcmp(&saved[rtr_console_items], saved_before, sizeof saved_before) == 0 &&
                           std::memcmp(&ids[rtr_console_items], ids_before, sizeof ids_before) == 0;
    check(exported == rtr_console_items && listed == rtr_console_items && untouched,
          "the character file and the game's own lists take 30 items and write nothing past them");
}

void check_window(int items, const char* what) {
    const NJS_POINT2 size = {308.0f, 184.0f};
    TWindowSubItemList* const window =
        create_sub_item_list_window(get_window_layout_position(3), &size, local_client_id);
    window->refresh();
    // The items, the battle items the game always lists and the meseta.
    check(window->item_count == items && window->entry_count > items && window->entry_count <= items + 6, what);
    window->queue_destruction();
}

// The bank's and the shops' lists and the menus a weapon is picked in, each made as the game makes it.
void check_menus(TObjPlayer* player, int items) {
    int weapons = 0;
    int sellable = 0; // the game leaves out what no shop buys, the mag
    s32 ids[rtr_most_items];
    rtr_list_room = rtr_most_items;
    const int count = player->inventory_objects->run_and_get_result(ids);
    rtr_list_room = rtr_console_items;
    for (int i = 0; i < count; ++i) {
        TItem* const item = find_item_by_id(ids[i]);
        weapons += item->item_type == 0;
        sellable += TShopEquipmentSellWindow::get_item_data_value(item) > 0;
    }

    TShopKeepItemWindow* const bank = new TShopKeepItemWindow(tl_05, nullptr, player);
    bank->rebuild_item_list();
    check(bank->entry_count == items, "the Check Room lists every item");
    bank->queue_destruction();
    TShopEquipmentSellWindow* const shop = new TShopEquipmentSellWindow(tl_05, nullptr, player, SHOP_TEXT_ARMS_SHOP);
    shop->build_sell_list();
    check(sellable > rtr_console_items && shop->entry_count == sellable,
          "the shop's sell list lists every item it buys");
    shop->queue_destruction();

    const NJS_POINT2 size = {308.0f, 184.0f};
    TWindowSubEquipKind* const equip = create_equip_kind_window(get_window_layout_position(3), &size, local_client_id);
    equip->add_equip_candidates_by_type(0);
    check(weapons > rtr_console_items && equip->entry_count >= weapons, "the equip list lists every weapon");
    equip->queue_destruction();
}

// An S-Rank's name: the letters typed for it only in front of a plain type's, and never a space in front.
void check_name(int group, int index, int grind, const char* letters, const char* wanted, const char* what) {
    TItemData data;
    init_srank_weapon_item(&data, letters, static_cast<u8>(group));
    data.data1.data_u8[2] = static_cast<u8>(index);
    data.data1.data_u8[3] = static_cast<u8>(grind);
    char name[64] = "";
    data.format_item_name(name);
    check(std::strcmp(name, wanted) == 0, what);
    if (std::strcmp(name, wanted) != 0)
        std::printf("preburst_rtr_check: the name is \"%s\", not \"%s\"\n", name, wanted);
}

void check_names() {
    check_name(0x7F, 0, 0, "", "NEEDLE", "a plain S-Rank with nothing typed shows its type");
    check_name(0x7F, 0, 5, "RAGOL", "RAGOL NEEDLE +5", "a plain S-Rank shows the typed name and its type");
    check_name(0x7F, 2, 0, "", "HOLY RAY", "a named S-Rank shows its name");
    check_name(0x7F, 2, 70, "RAGOL", "HOLY RAY +70", "a named S-Rank shows only its name");
}

// The save's items and record, read back into a new inventory as a loaded character's are.
void check_rebuilt(TObjPlayer* player, int items) {
    rebuild_player_inventory(player);
    check(held(player) == items, "a saved and loaded pack holds every item");
    rebuild_player_inventory(player);
    check(held(player) == items && player->inventory_objects->sort_items() == 1, "and again, and sorts");
}

bool holds_a_pack(TObjPlayer* player) {
    return find_pack(player, 1) != -1 || find_pack(player, 2) != -1 || find_pack(player, 3) != -1;
}

void gift(TObjPlayer* player) {
    const bool wanted = rtr_pack_tier() == 0 && !holds_a_pack(player) && held(player) <= rtr_console_items - 3;
    if (wanted) {
        give(player, 3, 0x11, 3);
        give(player, 3, 0x11, 3);
        give(player, 3, 0x11, 4);
        while (held(player) < rtr_console_items) {
            const int before = held(player);
            give(player, 0, 1, 0);
            if (held(player) == before)
                break;
        }
    }
    std::printf("preburst_rtr_gift: %s, %d of %d items, tier %d\n", wanted ? "given" : "not given", held(player),
                rtr_pack_capacity(), rtr_pack_tier());
    std::fflush(stdout);
}

void step(TObjPlayer* player, int number) {
    switch (number) {
    case 0:
        give(player, 3, 0x11, 4);
        give(player, 3, 0x11, 3);
        give(player, 3, 0x11, 3);
        fill(player, 30, "the pack holds 30 before any is used");
        check(!use(player, 2), "Elly's Grace is refused before Rico's Blessing");
        check(use(player, 1), "Rico's Blessing is taken");
        break;
    case 1:
        check(rtr_pack_tier() == 1 && rtr_pack_capacity() == 35 && held(player) == 29,
              "Rico's Blessing is used up and the pack holds 35");
        check(!use(player, 1), "a second Rico's Blessing is refused");
        break;
    case 2:
        check(rtr_pack_tier() == 1 && held(player) == 29, "the refused one is still there");
        fill(player, 35, "the pack fills to 35 and a 36th item is refused");
        check(player->inventory_objects->sort_items() == 1 && held(player) == 35, "35 items sort");
        check_lists(player);
        check_window(35, "the Item List window lists all 35");
        check(use(player, 2), "Elly's Grace is taken after Rico's Blessing");
        break;
    case 3:
        check(rtr_pack_tier() == 2 && rtr_pack_capacity() == 40 && held(player) == 34,
              "Elly's Grace is used up and the pack holds 40");
        give(player, 3, 0x11, 5);
        check(use(player, 3), "Soul of Heathcliff is taken after Elly's Grace");
        break;
    case 4:
        check(rtr_pack_tier() == 3 && rtr_pack_capacity() == 45 && held(player) == 34,
              "Soul of Heathcliff is used up and the pack holds 45");
        fill(player, 45, "the pack fills to 45 and a 46th item is refused");
        check(player->inventory_objects->sort_items() == 1, "45 items sort");
        check_lists(player);
        check_window(45, "the Item List window lists all 45");
        check_menus(player, 45);
        check_rebuilt(player, 45);
        check_names();
        break;
    case 5: {
        // The bank's balance, blank before override/TWindowDeposit_set_meseta.cpp. The window stays, for a picture.
        TWindowDeposit* const bank = new TWindowDeposit(static_cast<s16>(local_client_id));
        const auto* const amount = static_cast<TWindowItemNumber*>(bank->get_array_entry(1));
        const s32 color = amount->color;
        bank->set_meseta(123456);
        check(amount->value == 123456 && amount->color == color, "the bank's window shows the balance");
        break;
    }
    default:
        std::printf("preburst_rtr_check: %d failures\n", failures);
        asked = false;
        break;
    }
    std::fflush(stdout);
}

} // namespace

extern "C" void preburst_rtr_packs_check_start(void) { asked = true; }

extern "C" void preburst_rtr_packs_gift_start(void) { gift_asked = true; }

extern "C" void preburst_rtr_packs_check_poll(void) {
    if ((!asked && !gift_asked) || main_phase_state.cur != offline_game_phase || get_current_floor() != 0 ||
        is_area_change_pending() != 0)
        return;
    TObjPlayer* const player = get_player_by_client_id(local_client_id);
    if (player == NULL)
        return;
    const int since = ++stood - first_step;
    if (gift_asked) {
        if (since >= 0) {
            gift_asked = false;
            gift(player);
        }
        return;
    }
    if (since >= 0 && since % step_length == 0)
        step(player, since / step_length);
}
