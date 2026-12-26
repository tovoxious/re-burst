// sonar-override: psov3 .text:0x8006EC20 change
// Return to Ragol's item packs (seam/rtr_packs.h): the character's own capacity in place of 30.
#include "rtr_packs.h"

s32 TObjBagWarnWin::should_show_warning() {
    TObjPlayer *ctrl;
    if (get_guild_quest_list_stage() != 3) {
        return 0;
    }
    if (get_challenge_record_window_mode() != CHALLENGE_RECORD_WINDOW_CLOSED) {
        return 0;
    }
    ctrl = get_player_by_client_id(local_client_id);
    if (ctrl == NULL) {
        return 0;
    }
    switch (get_current_floor_area()) {
    case AREA_PIONEER2_EP1:
        if (ctrl->position.x <= -100.0f || ctrl->position.x >= 330.0f) {
            return 0;
        }
        break;
    case AREA_PIONEER2_EP2:
        if (ctrl->position.x <= -40.0f || ctrl->position.z <= -175.0f) {
            return 0;
        }
        break;
    }
    ctrl = get_player_by_client_id(local_client_id);
    if (ctrl == NULL || ctrl->inventory_objects->item_count < rtr_pack_capacity_of(ctrl->inventory_objects)) {
        return 0;
    }
    return 1;
}
