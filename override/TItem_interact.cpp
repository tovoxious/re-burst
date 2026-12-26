// sonar-override: psov3 .text:0x801022FC change
// Return to Ragol: the time of the local player's own request, for the co-op test (seam/rtr_pickup.cpp). Otherwise the
// game's lines.
#include "preburst_seam.h"

void TItem::interact(u16 client) {
    u16 id = client;
    if (id != NO_ENTITY_ID) {
        if ((get_player_by_client_id(id))->can_pickup_item_by_id(this) != 0 && !has_interactor()) {
            TObjColli::interact(client);
            G_PickUpItemRequest_6x5A cmd;
            cmd.header.client_id = client;
            cmd.item_id = get_item_id();
            cmd.floor = get_current_floor();
            preburst_rtr_pickup_asked(client, cmd.item_id);
            cmd.send();
            pickup_wait_frames = 0;
        }
    } else {
        TObjColli::interact(0xFFFF);
    }
}
