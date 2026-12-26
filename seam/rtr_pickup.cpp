// SPDX-License-Identifier: GPL-3.0-or-later
// How long an item takes to pick up in a server's game (preburst_seam.h, --rtr-pickup-check). The game leader's copy
// decides who gets an item, so its own request is answered at once and another player's crosses the link and back.
// The check drops an item the player holds and takes it again, as a player's hands would, and only counts when asked
// for. It is only for a test character.
#include "preburst_seam.h"

#include "pso/item/TItem.h"
#include "pso/map/FloorArea.h"
#include "pso/map/FloorMapSelection.h"
#include "pso/map/FloorTransition.h"
#include "pso/network/TLobby.h"
#include "pso/network/client_id.h"
#include "pso/network/protocol/subcmd_6x.h"
#include "pso/player/PlayerCommands.h"
#include "pso/player/PlayerSlots.h"
#include "pso/player/TObjPlayer.h"
#include "pso/player/TPlyItem.h"
#include "pso/ui/keyboard/SystemBootInit.h"
#include "pso/npc/NpcPartnerControl.h"

#include <chrono>
#include <cstdio>

namespace {

using Clock = std::chrono::steady_clock;

constexpr int settle = 300;    // updates after both players stand
constexpr int pause = 60;      // between a drop and its pickup, and between rounds
constexpr int give_up = 600;   // updates to wait for one drop or one pickup
constexpr int most_items = 45; // a full pack

uint32_t asked_item;
Clock::time_point asked_at;
bool waiting;

enum class Step { idle, dropping, taking };
int rounds;
int wanted_floor;
bool lost;
int done;
int late;
int counted; // updates in this step
Step step = Step::idle;
s32 item_id = -1;

bool in_server_game() { return TLobby::protocol_instance != nullptr && get_current_floor_area() != AREA_LOBBY; }

int players() {
    int count = 0;
    for (int i = 0; i < CLIENT_SLOT_COUNT; ++i)
        count += player_slot_table[i] != nullptr;
    return count;
}

// An item that is only carried: dropping a worn one would change the character.
s32 carried_item(TObjPlayer* player) {
    s32 ids[most_items];
    const int count = player->inventory_objects->run_and_get_result(ids);
    for (int i = 0; i < count; ++i) {
        TItem* const item = find_item_by_id(ids[i]);
        if (item != nullptr && !item->is_equipped())
            return ids[i];
    }
    return -1;
}

void next(Step to) {
    step = to;
    counted = 0;
}

void missed(const char* what) {
    ++late;
    std::printf("rtr_pickup_check: item %d was not %s in %d updates\n", static_cast<int>(item_id), what, give_up);
    next(Step::idle);
}

} // namespace

extern "C" void preburst_rtr_pickup_asked(uint32_t client, uint32_t item) {
    if (static_cast<s32>(client) != local_client_id || !in_server_game())
        return;
    asked_item = item;
    asked_at = Clock::now();
    waiting = true;
}

extern "C" void preburst_rtr_pickup_answered(uint32_t client, uint32_t item) {
    if (!waiting || static_cast<s32>(client) != local_client_id || item != asked_item)
        return;
    waiting = false;
    const std::chrono::duration<double, std::milli> took = Clock::now() - asked_at;
    std::printf("rtr_pickup: %08X %.1f\n", static_cast<unsigned>(item), took.count());
    std::fflush(stdout);
}

extern "C" void preburst_rtr_pickup_check_start(int times, int floor) {
    rounds = times;
    wanted_floor = floor;
}

extern "C" void preburst_rtr_pickup_check_poll(void) {
    if (lost != (TLobby::lobby_state == LOBBY_STATE_CONNECTION_LOST)) {
        lost = !lost;
        std::printf("rtr_online: %s\n",
                    lost ? "the connection is lost, the game shows its message" : "the message is closed");
        std::fflush(stdout);
    }
    if (rounds == 0)
        return;
    TObjPlayer* const player =
        in_server_game() && is_area_change_pending() == 0 ? get_player_by_client_id(local_client_id) : nullptr;
    if (player == nullptr || players() < 2) {
        next(Step::idle);
        counted = -settle;
        return;
    }
    ++counted;
    if (get_current_floor() != wanted_floor) {
        // The four calls of a quest's go_floor, as seam/floor.cpp makes them. Each copy moves its own player.
        if (counted == 0) {
            floor_transition_state.set_next_floor(wanted_floor, get_floor_map_terrain(wanted_floor));
            request_area_change();
            send_inter_level_warp_all(floor_transition_state.get_next_floor());
            send_6x21_inter_level_warp(player, floor_transition_state.get_next_floor());
        }
        return;
    }
    TItem* item = item_id == -1 ? nullptr : find_item_by_id(item_id);
    switch (step) {
    case Step::idle:
        if (counted < pause)
            return;
        if (done + late == rounds) {
            std::printf("rtr_pickup_check: %d taken, %d not\n", done, late);
            std::fflush(stdout);
            rounds = 0;
            return;
        }
        item_id = carried_item(player);
        item = item_id == -1 ? nullptr : find_item_by_id(item_id);
        if (item == nullptr) {
            missed("held");
            return;
        }
        player->request_item_drop(item_id, item->get_amount());
        next(Step::dropping);
        return;
    case Step::dropping:
        if (item == nullptr || item->get_mode() != ITEM_MODE_GROUND) {
            if (counted > give_up)
                missed("dropped");
            return;
        }
        if (counted < pause)
            return;
        item->interact(static_cast<u16>(local_client_id));
        next(Step::taking);
        return;
    case Step::taking:
        if (item != nullptr && item->get_mode() == ITEM_MODE_OWNED) {
            ++done;
            next(Step::idle);
        } else if (counted > give_up) {
            missed("taken");
        }
        return;
    }
}
