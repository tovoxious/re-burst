// sonar-override: psov3 .text:0x801021AC change
// Return to Ragol: the time of the answer to the local player's request, for the co-op test (seam/rtr_pickup.cpp).
// Otherwise the game's lines.
#include "preburst_seam.h"

void handle_6x59_pick_up_item(game_subcommand *subcommand) {
    G_PickUpItem_6x59 *cmd = static_cast<G_PickUpItem_6x59 *>(subcommand);
    cmd->bswap();
    preburst_rtr_pickup_answered(cmd->client_id2, cmd->item_id);
    const s16 floor = cmd->floor;
    TObjPlayer *player = get_player_by_client_id(cmd->client_id2);
    if (player != NULL) {
        TItem *item = find_item_by_id(cmd->item_id);
        if (item != NULL) {
            item->interactor = NO_ENTITY_ID;
            if (item->get_item_type() == ITEM_TYPE_MESETA) {
                item->handle_pickup(floor, player);
                item->play_pickup_effect(floor, player);
            } else if (player->can_pickup_item_by_id(item) == 1) {
                item->handle_pickup(floor, player);
                item->play_pickup_effect(floor, player);
            }
        } else {
            FloorItem *entry = find_item_condition(floor, cmd->item_id);
            if (entry != NULL) {
                TItemData *data = &entry->item;
                if (data->data1.data_u8[0] == ITEM_TYPE_MESETA) {
                    TItem *created = create_item(data);
                    if (created != NULL) {
                        created->handle_pickup(floor, player);
                    }
                } else if (player->can_pickup_item(data) == 1) {
                    TItem *created = create_item(data);
                    if (created != NULL) {
                        created->handle_pickup(floor, player);
                    }
                }
            } else {
                item_desync_detected = 1;
            }
        }
    }
}
