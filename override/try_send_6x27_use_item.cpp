// sonar-override: psov3 .text:0x801B7F4C change
// Return to Ragol's item packs (seam/rtr_packs.h): a pack out of order is refused as an item that cannot be used now.
#include "rtr_packs.h"

s32 try_send_6x27_use_item(TObjPlayer *player, s32 key) {
    G_UseItem_6x27 cmd;
    TItem *temp;
    if (TFontSmallLobby::is_current_area_lobby()) {
        return 0;
    }
    TItemList *list = player->inventory_objects->start_inventory_update(key);
    if (list == NULL) {
        return 0;
    }
    temp = list->get_owner_if_alive();
    if (temp == NULL) {
        return 0;
    }
    const int pack = rtr_pack_item(temp);
    if (!player->can_use_item(temp) || (pack != 0 && !rtr_pack_usable(player, pack))) {
        play_sound_effect(0x3816, 0, 0, 0);
        return 0;
    }
    if ((player != NULL) && player->is_remotely_controlled()) {
        return 0;
    }
    cmd.init();
    cmd.header.client_id = player->get_entity_id();
    cmd.item_id = key;
    cmd.send();
    return 1;
}
